#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PUERTO_TCP  8080
#define TAM_BUFFER  1024

// Conecta al broker TCP, se registra como publicador y envía eventos de un partido
int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s <ip_broker> <tema_partido>\n", argv[0]);
        fprintf(stderr, "Ej:  %s 127.0.0.1 \"Colombia vs Brasil\"\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *ip_broker = argv[1];
    const char *tema      = argv[2];

    int fd_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_socket < 0) { perror("socket"); return EXIT_FAILURE; }

    struct sockaddr_in dir_broker;
    memset(&dir_broker, 0, sizeof(dir_broker));
    dir_broker.sin_family = AF_INET;
    dir_broker.sin_port   = htons(PUERTO_TCP);
    if (inet_pton(AF_INET, ip_broker, &dir_broker.sin_addr) <= 0) {
        fprintf(stderr, "Dirección IP inválida: %s\n", ip_broker);
        return EXIT_FAILURE;
    }

    if (connect(fd_socket, (struct sockaddr *)&dir_broker, sizeof(dir_broker)) < 0) {
        perror("connect");
        return EXIT_FAILURE;
    }
    printf("[PUBLISHER TCP] Conectado al broker %s:%d\n", ip_broker, PUERTO_TCP);

    if (send(fd_socket, "PUB\n", 4, 0) < 0) { perror("send registro"); return EXIT_FAILURE; }
    printf("[PUBLISHER TCP] Registrado como publicador — tema: '%s'\n", tema);

    const char *eventos[] = {
        "[SEQ:01] Inicio del partido",
        "[SEQ:02] Gol de Colombia al minuto 12 — 1-0",
        "[SEQ:03] Falta cometida por jugador 7 de Brasil",
        "[SEQ:04] Tarjeta amarilla al numero 10 de Brasil",
        "[SEQ:05] Cambio en Colombia: jugador 9 entra por jugador 11",
        "[SEQ:06] Gol de Brasil al minuto 34 — Empate 1-1",
        "[SEQ:07] Fin del primer tiempo: Colombia 1 - Brasil 1",
        "[SEQ:08] Inicio del segundo tiempo",
        "[SEQ:09] Gol de Colombia al minuto 67 — 2-1",
        "[SEQ:10] Tarjeta roja al numero 5 de Brasil — Brasil queda con 10",
        "[SEQ:11] Gol de Colombia al minuto 89 — 3-1",
        "[SEQ:12] Fin del partido: Colombia 3 - Brasil 1"
    };
    int total_eventos = (int)(sizeof(eventos) / sizeof(eventos[0]));

    char buffer[TAM_BUFFER];
    for (int i = 0; i < total_eventos; i++) {
        int largo = snprintf(buffer, sizeof(buffer), "MSG|%s|%s\n", tema, eventos[i]);
        if (largo < 0 || largo >= (int)sizeof(buffer)) {
            fprintf(stderr, "Mensaje demasiado largo, omitido.\n");
            continue;
        }

        int enviado = send(fd_socket, buffer, (size_t)largo, 0);
        if (enviado < 0) {
            perror("send mensaje");
            break;
        }

        printf("[PUBLISHER] Enviado (%d/%d): %s\n", i + 1, total_eventos, eventos[i]);
        sleep(1);
    }

    close(fd_socket);
    printf("[PUBLISHER TCP] Desconectado del broker.\n");
    return 0;
}
