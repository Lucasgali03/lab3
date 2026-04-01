#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PUERTO_BROKER   9090
#define TAM_BUFFER      1024
#define TIMEOUT_ACK     5

// Se suscribe al broker UDP, espera confirmación y muestra los mensajes recibidos
int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s <ip_broker> <tema1> [tema2] ...\n", argv[0]);
        fprintf(stderr, "Ej:  %s 127.0.0.1 \"Argentina vs Peru\"\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *ip_broker = argv[1];

    int fd_socket = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd_socket < 0) { perror("socket"); return EXIT_FAILURE; }

    struct sockaddr_in dir_local;
    memset(&dir_local, 0, sizeof(dir_local));
    dir_local.sin_family      = AF_INET;
    dir_local.sin_addr.s_addr = INADDR_ANY;
    dir_local.sin_port        = htons(0);

    if (bind(fd_socket, (struct sockaddr *)&dir_local, sizeof(dir_local)) < 0) {
        perror("bind"); return EXIT_FAILURE;
    }

    socklen_t tam_local = sizeof(dir_local);
    getsockname(fd_socket, (struct sockaddr *)&dir_local, &tam_local);
    printf("[SUBSCRIBER UDP] Enlazado al puerto local %d\n",
           ntohs(dir_local.sin_port));

    struct sockaddr_in dir_broker;
    memset(&dir_broker, 0, sizeof(dir_broker));
    dir_broker.sin_family = AF_INET;
    dir_broker.sin_port   = htons(PUERTO_BROKER);
    if (inet_pton(AF_INET, ip_broker, &dir_broker.sin_addr) <= 0) {
        fprintf(stderr, "IP inválida: %s\n", ip_broker);
        return EXIT_FAILURE;
    }

    char msg_registro[TAM_BUFFER] = "SUB|";
    for (int i = 2; i < argc; i++) {
        strncat(msg_registro, argv[i], sizeof(msg_registro) - strlen(msg_registro) - 2);
        if (i < argc - 1)
            strncat(msg_registro, ",", sizeof(msg_registro) - strlen(msg_registro) - 1);
    }
    strncat(msg_registro, "\n", sizeof(msg_registro) - strlen(msg_registro) - 1);

    sendto(fd_socket, msg_registro, strlen(msg_registro), 0,
           (struct sockaddr *)&dir_broker, sizeof(dir_broker));

    printf("[SUBSCRIBER UDP] Suscripción enviada al broker %s:%d\n",
           ip_broker, PUERTO_BROKER);

    fd_set conjunto_lectura;
    FD_ZERO(&conjunto_lectura);
    FD_SET(fd_socket, &conjunto_lectura);
    struct timeval espera = { TIMEOUT_ACK, 0 };

    int resultado = select(fd_socket + 1, &conjunto_lectura, NULL, NULL, &espera);
    if (resultado == 0) {
        fprintf(stderr, "[SUBSCRIBER UDP] ADVERTENCIA: Sin ACK del broker "
                "(el datagrama SUB pudo perderse). Reintente.\n");
        close(fd_socket);
        return EXIT_FAILURE;
    } else if (resultado < 0) {
        perror("select"); close(fd_socket); return EXIT_FAILURE;
    }

    char buf_ack[32];
    recvfrom(fd_socket, buf_ack, sizeof(buf_ack) - 1, 0, NULL, NULL);
    printf("[SUBSCRIBER UDP] ACK recibido. Suscripción confirmada.\n");

    printf("[SUBSCRIBER UDP] Esperando actualizaciones...\n");
    printf("─────────────────────────────────────────────────────\n");

    char buffer[TAM_BUFFER];
    int  contador_msgs  = 0;
    int  ultima_sec     = 0;
    int  fuera_de_orden = 0;

    while (1) {
        int bytes = recvfrom(fd_socket, buffer, sizeof(buffer) - 1, 0, NULL, NULL);
        if (bytes < 0) { perror("recvfrom"); break; }
        buffer[bytes] = '\0';

        time_t ahora = time(NULL);
        struct tm *t = localtime(&ahora);
        char marca[20];
        strftime(marca, sizeof(marca), "%H:%M:%S", t);

        contador_msgs++;

        int sec = 0;
        char *ptr_sec = strstr(buffer, "[SEQ:");
        if (ptr_sec) sscanf(ptr_sec, "[SEQ:%d]", &sec);

        if (sec > 0 && sec < ultima_sec) {
            fuera_de_orden++;
            printf("[%s] *** DESORDEN: esperaba >%d, llego %d: %s",
                   marca, ultima_sec, sec, buffer);
        } else {
            printf("[%s] MSG#%02d -> %s", marca, contador_msgs, buffer);
        }
        if (sec > ultima_sec) ultima_sec = sec;

        fflush(stdout);
    }

    printf("─────────────────────────────────────────────────────\n");
    printf("[SUBSCRIBER UDP] Total mensajes recibidos : %d\n", contador_msgs);
    printf("[SUBSCRIBER UDP] Mensajes fuera de orden  : %d\n", fuera_de_orden);

    close(fd_socket);
    return 0;
}
