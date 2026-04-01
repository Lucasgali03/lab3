#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PUERTO_UDP    9090
#define MAX_SUBS      100
#define MAX_TEMAS     10
#define TAM_TEMA      128
#define TAM_BUFFER    1024

typedef struct {
    struct sockaddr_in direccion;
    char  temas[MAX_TEMAS][TAM_TEMA];
    int   num_temas;
    int   activo;
} SuscriptorUDP;

SuscriptorUDP suscriptores[MAX_SUBS];
int           total_sus = 0;

// Extrae los temas separados por coma y los guarda en el suscriptor
void parsear_temas(const char *cadena_temas, SuscriptorUDP *sus) {
    char copia[TAM_BUFFER];
    strncpy(copia, cadena_temas, TAM_BUFFER - 1);
    copia[TAM_BUFFER - 1] = '\0';

    sus->num_temas = 0;
    char *tok = strtok(copia, ",\n\r");
    while (tok && sus->num_temas < MAX_TEMAS) {
        strncpy(sus->temas[sus->num_temas], tok, TAM_TEMA - 1);
        sus->temas[sus->num_temas][TAM_TEMA - 1] = '\0';
        sus->num_temas++;
        tok = strtok(NULL, ",\n\r");
    }
}

// Busca un suscriptor por dirección. Si no existe, lo agrega al arreglo
int buscar_o_agregar_suscriptor(struct sockaddr_in *dir) {
    for (int i = 0; i < total_sus; i++) {
        if (suscriptores[i].direccion.sin_addr.s_addr == dir->sin_addr.s_addr &&
            suscriptores[i].direccion.sin_port        == dir->sin_port) {
            return i;
        }
    }
    if (total_sus >= MAX_SUBS) {
        fprintf(stderr, "[BROKER UDP] ¡Límite de suscriptores alcanzado!\n");
        return -1;
    }
    return total_sus++;
}

// Punto de entrada: recibe datagramas en un bucle y los procesa según su tipo
int main(void) {
    int fd_socket = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd_socket < 0) { perror("socket"); return EXIT_FAILURE; }

    struct sockaddr_in dir_servidor;
    memset(&dir_servidor, 0, sizeof(dir_servidor));
    dir_servidor.sin_family      = AF_INET;
    dir_servidor.sin_addr.s_addr = INADDR_ANY;
    dir_servidor.sin_port        = htons(PUERTO_UDP);

    if (bind(fd_socket, (struct sockaddr *)&dir_servidor, sizeof(dir_servidor)) < 0) {
        perror("bind"); return EXIT_FAILURE;
    }

    printf("╔══════════════════════════════════════╗\n");
    printf("║  BROKER UDP iniciado en puerto %d  ║\n", PUERTO_UDP);
    printf("╚══════════════════════════════════════╝\n");
    printf("[BROKER UDP] Sin hilos: procesamiento secuencial de datagramas.\n\n");

    char               buffer[TAM_BUFFER];
    struct sockaddr_in dir_cliente;
    socklen_t          tam_cliente = sizeof(dir_cliente);

    while (1) {
        int bytes = recvfrom(fd_socket, buffer, sizeof(buffer) - 1, 0,
                             (struct sockaddr *)&dir_cliente, &tam_cliente);
        if (bytes < 0) { perror("recvfrom"); continue; }
        buffer[bytes] = '\0';

        if (strncmp(buffer, "SUB|", 4) == 0) {
            int idx = buscar_o_agregar_suscriptor(&dir_cliente);
            if (idx < 0) continue;

            suscriptores[idx].direccion = dir_cliente;
            suscriptores[idx].activo = 1;
            parsear_temas(buffer + 4, &suscriptores[idx]);

            printf("[BROKER UDP] Suscriptor registrado — %s:%d — temas: ",
                   inet_ntoa(dir_cliente.sin_addr),
                   ntohs(dir_cliente.sin_port));
            for (int i = 0; i < suscriptores[idx].num_temas; i++)
                printf("'%s' ", suscriptores[idx].temas[i]);
            printf("\n");

            sendto(fd_socket, "ACK\n", 4, 0,
                   (struct sockaddr *)&dir_cliente, tam_cliente);

        } else if (strncmp(buffer, "MSG|", 4) == 0) {
            char *ptr_tema = buffer + 4;
            char *ptr_contenido = strchr(ptr_tema, '|');
            if (!ptr_contenido) {
                printf("[BROKER UDP] Formato de MSG inválido, ignorado.\n");
                continue;
            }
            *ptr_contenido = '\0';
            ptr_contenido++;

            char *salto = strpbrk(ptr_contenido, "\r\n");
            if (salto) *salto = '\0';

            printf("[BROKER UDP] MSG recibido — tema='%s' contenido='%s'\n",
                   ptr_tema, ptr_contenido);

            char salida[TAM_BUFFER];
            snprintf(salida, sizeof(salida), "[%s] %s\n", ptr_tema, ptr_contenido);

            int reenviados = 0;
            for (int i = 0; i < total_sus; i++) {
                if (!suscriptores[i].activo) continue;
                for (int j = 0; j < suscriptores[i].num_temas; j++) {
                    if (strcmp(suscriptores[i].temas[j], ptr_tema) == 0) {
                        sendto(fd_socket, salida, strlen(salida), 0,
                               (struct sockaddr *)&suscriptores[i].direccion,
                               sizeof(suscriptores[i].direccion));
                        reenviados++;
                        break;
                    }
                }
            }
            printf("[BROKER UDP] Datagrama enviado a %d suscriptor(es).\n", reenviados);

        } else if (strncmp(buffer, "UNSUB", 5) == 0) {
            for (int i = 0; i < total_sus; i++) {
                if (suscriptores[i].direccion.sin_addr.s_addr == dir_cliente.sin_addr.s_addr &&
                    suscriptores[i].direccion.sin_port        == dir_cliente.sin_port) {
                    suscriptores[i].activo = 0;
                    printf("[BROKER UDP] Suscriptor %s:%d desregistrado.\n",
                           inet_ntoa(dir_cliente.sin_addr),
                           ntohs(dir_cliente.sin_port));
                    break;
                }
            }

        } else {
            printf("[BROKER UDP] Datagrama desconocido de %s:%d: '%s'\n",
                   inet_ntoa(dir_cliente.sin_addr),
                   ntohs(dir_cliente.sin_port), buffer);
        }
    }

    close(fd_socket);
    return 0;
}
