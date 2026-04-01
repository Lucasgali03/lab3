#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PUERTO_UDP  9090
#define TAM_BUFFER  1024

// Envía eventos de un partido al broker usando datagramas UDP
int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s <ip_broker> <tema_partido>\n", argv[0]);
        fprintf(stderr, "Ej:  %s 127.0.0.1 \"Argentina vs Peru\"\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *ip_broker = argv[1];
    const char *tema      = argv[2];

    int fd_socket = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd_socket < 0) { perror("socket"); return EXIT_FAILURE; }

    struct sockaddr_in dir_broker;
    memset(&dir_broker, 0, sizeof(dir_broker));
    dir_broker.sin_family = AF_INET;
    dir_broker.sin_port   = htons(PUERTO_UDP);
    if (inet_pton(AF_INET, ip_broker, &dir_broker.sin_addr) <= 0) {
        fprintf(stderr, "IP inválida: %s\n", ip_broker);
        return EXIT_FAILURE;
    }

    printf("[PUBLISHER UDP] Iniciado — tema: '%s' → broker %s:%d\n",
           tema, ip_broker, PUERTO_UDP);
    printf("[PUBLISHER UDP] ATENCIÓN: UDP no garantiza entrega ni orden.\n\n");

    const char *eventos[] = {
        "[SEQ:01] Inicio del partido",
        "[SEQ:02] Gol de Argentina al minuto 8 — 1-0",
        "[SEQ:03] Fuera de lugar anulado al minuto 15",
        "[SEQ:04] Tarjeta amarilla al numero 6 de Peru",
        "[SEQ:05] Cambio en Peru: jugador 11 entra por jugador 9",
        "[SEQ:06] Gol de Peru al minuto 40 — Empate 1-1",
        "[SEQ:07] Fin del primer tiempo: Argentina 1 - Peru 1",
        "[SEQ:08] Inicio del segundo tiempo",
        "[SEQ:09] Gol de Argentina al minuto 55 — 2-1",
        "[SEQ:10] Tiro al palo de Peru al minuto 70",
        "[SEQ:11] Gol de Argentina al minuto 82 — 3-1",
        "[SEQ:12] Fin del partido: Argentina 3 - Peru 1"
    };
    int total_eventos = (int)(sizeof(eventos) / sizeof(eventos[0]));

    socklen_t tam_broker = sizeof(dir_broker);
    char buffer[TAM_BUFFER];

    for (int i = 0; i < total_eventos; i++) {
        int largo = snprintf(buffer, sizeof(buffer), "MSG|%s|%s\n", tema, eventos[i]);

        int enviado = sendto(fd_socket, buffer, (size_t)largo, 0,
                             (struct sockaddr *)&dir_broker, tam_broker);
        if (enviado < 0) {
            perror("sendto");
            continue;
        }

        printf("[PUBLISHER UDP] Datagrama #%02d enviado: %s\n", i + 1, eventos[i]);

        struct timespec pausa = { 0, 500000000L };
        nanosleep(&pausa, NULL);
    }

    close(fd_socket);
    printf("\n[PUBLISHER UDP] Todos los datagramas enviados. Fin.\n");
    return 0;
}
