#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PUERTO_TCP  8080
#define TAM_BUFFER  1024

// Se conecta al broker TCP, se suscribe a uno o más temas y muestra los mensajes recibidos
int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s <ip_broker> <tema1> [tema2] ...\n", argv[0]);
        fprintf(stderr, "Ej:  %s 127.0.0.1 \"Colombia vs Brasil\"\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *ip_broker = argv[1];

    int fd_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_socket < 0) { perror("socket"); return EXIT_FAILURE; }

    struct sockaddr_in dir_broker;
    memset(&dir_broker, 0, sizeof(dir_broker));
    dir_broker.sin_family = AF_INET;
    dir_broker.sin_port   = htons(PUERTO_TCP);
    if (inet_pton(AF_INET, ip_broker, &dir_broker.sin_addr) <= 0) {
        fprintf(stderr, "IP inválida: %s\n", ip_broker);
        return EXIT_FAILURE;
    }

    if (connect(fd_socket, (struct sockaddr *)&dir_broker, sizeof(dir_broker)) < 0) {
        perror("connect");
        return EXIT_FAILURE;
    }
    printf("[SUBSCRIBER TCP] Conectado al broker %s:%d\n", ip_broker, PUERTO_TCP);

    char msg_registro[TAM_BUFFER] = "SUB|";
    for (int i = 2; i < argc; i++) {
        strncat(msg_registro, argv[i], sizeof(msg_registro) - strlen(msg_registro) - 2);
        if (i < argc - 1)
            strncat(msg_registro, ",", sizeof(msg_registro) - strlen(msg_registro) - 1);
    }
    strncat(msg_registro, "\n", sizeof(msg_registro) - strlen(msg_registro) - 1);

    if (send(fd_socket, msg_registro, strlen(msg_registro), 0) < 0) {
        perror("send suscripción");
        return EXIT_FAILURE;
    }

    printf("[SUBSCRIBER TCP] Suscrito a tema(s): ");
    for (int i = 2; i < argc; i++) printf("'%s' ", argv[i]);
    printf("\n");
    printf("[SUBSCRIBER TCP] Esperando actualizaciones...\n");
    printf("─────────────────────────────────────────────\n");

    char buffer[TAM_BUFFER];
    int  contador_msgs = 0;
    int  bytes_leidos;

    while ((bytes_leidos = recv(fd_socket, buffer, sizeof(buffer) - 1, 0)) > 0) {
        buffer[bytes_leidos] = '\0';

        time_t ahora = time(NULL);
        struct tm *t = localtime(&ahora);
        char marca_tiempo[20];
        strftime(marca_tiempo, sizeof(marca_tiempo), "%H:%M:%S", t);

        contador_msgs++;
        printf("[%s] MSG#%02d → %s", marca_tiempo, contador_msgs, buffer);
        fflush(stdout);
    }

    if (bytes_leidos == 0) {
        printf("─────────────────────────────────────────────\n");
        printf("[SUBSCRIBER TCP] El broker cerró la conexión.\n");
    } else {
        perror("recv");
    }

    printf("[SUBSCRIBER TCP] Total mensajes recibidos: %d\n", contador_msgs);
    close(fd_socket);
    return 0;
}
