#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PUERTO_TCP      8080
#define MAX_CLIENTES    100
#define TAM_BUFFER      1024
#define MAX_TEMAS       10
#define TAM_TEMA        128

typedef struct {
    int  fd_socket;
    char temas[MAX_TEMAS][TAM_TEMA];
    int  num_temas;
    int  activo;
} Suscriptor;

Suscriptor      suscriptores[MAX_CLIENTES];
int             total_suscriptores = 0;
pthread_mutex_t mutex_sus = PTHREAD_MUTEX_INITIALIZER;

// Parsea el mensaje SUB y extrae los temas del suscriptor
void parsear_suscripcion(const char *msg, Suscriptor *sus) {
    const char *parte_temas = strchr(msg, '|');
    if (!parte_temas) return;
    parte_temas++;

    char copia[TAM_BUFFER];
    strncpy(copia, parte_temas, TAM_BUFFER - 1);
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

// Reenvía un mensaje a todos los suscriptores que estén suscritos al tema dado
void reenviar_a_suscriptores(const char *tema, const char *contenido) {
    char salida[TAM_BUFFER];
    snprintf(salida, sizeof(salida), "[%s] %s\n", tema, contenido);

    pthread_mutex_lock(&mutex_sus);

    int reenviados = 0;
    for (int i = 0; i < total_suscriptores; i++) {
        if (!suscriptores[i].activo) continue;

        for (int j = 0; j < suscriptores[i].num_temas; j++) {
            if (strcmp(suscriptores[i].temas[j], tema) == 0) {
                int enviado = send(suscriptores[i].fd_socket, salida, strlen(salida), 0);
                if (enviado < 0) {
                    suscriptores[i].activo = 0;
                    printf("[BROKER] Suscriptor fd=%d desconectado inesperadamente.\n",
                           suscriptores[i].fd_socket);
                } else {
                    reenviados++;
                }
                break;
            }
        }
    }

    pthread_mutex_unlock(&mutex_sus);
    printf("[BROKER] Mensaje reenviado a %d suscriptor(es).\n", reenviados);
}

// Maneja la conexion de un cliente (hilo). Determina si es PUB o SUB y actúa acorde
void *manejar_cliente(void *arg) {
    int fd_cliente = *(int *)arg;
    free(arg);

    char buffer[TAM_BUFFER];
    int n = recv(fd_cliente, buffer, sizeof(buffer) - 1, 0);
    if (n <= 0) { close(fd_cliente); return NULL; }
    buffer[n] = '\0';

    if (strncmp(buffer, "PUB", 3) == 0) {
        printf("[BROKER] Publicador conectado (fd=%d)\n", fd_cliente);

        while ((n = recv(fd_cliente, buffer, sizeof(buffer) - 1, 0)) > 0) {
            buffer[n] = '\0';

            if (strncmp(buffer, "MSG|", 4) == 0) {
                char *ptr_tema = buffer + 4;
                char *ptr_contenido = strchr(ptr_tema, '|');
                if (!ptr_contenido) continue;

                *ptr_contenido = '\0';
                ptr_contenido++;

                char *salto = strpbrk(ptr_contenido, "\r\n");
                if (salto) *salto = '\0';

                printf("[BROKER] MSG recibido — tema='%s' contenido='%s'\n",
                       ptr_tema, ptr_contenido);

                reenviar_a_suscriptores(ptr_tema, ptr_contenido);
            }
        }
        printf("[BROKER] Publicador desconectado (fd=%d)\n", fd_cliente);

    } else if (strncmp(buffer, "SUB|", 4) == 0) {
        pthread_mutex_lock(&mutex_sus);

        if (total_suscriptores >= MAX_CLIENTES) {
            pthread_mutex_unlock(&mutex_sus);
            printf("[BROKER] Límite de suscriptores alcanzado, rechazando fd=%d\n", fd_cliente);
            close(fd_cliente);
            return NULL;
        }

        int idx = total_suscriptores++;
        suscriptores[idx].fd_socket = fd_cliente;
        suscriptores[idx].activo = 1;
        parsear_suscripcion(buffer, &suscriptores[idx]);

        printf("[BROKER] Suscriptor conectado (fd=%d) — temas: ", fd_cliente);
        for (int i = 0; i < suscriptores[idx].num_temas; i++)
            printf("'%s' ", suscriptores[idx].temas[i]);
        printf("\n");

        pthread_mutex_unlock(&mutex_sus);

        while ((n = recv(fd_cliente, buffer, sizeof(buffer) - 1, 0)) > 0);

        pthread_mutex_lock(&mutex_sus);
        suscriptores[idx].activo = 0;
        pthread_mutex_unlock(&mutex_sus);

        printf("[BROKER] Suscriptor desconectado (fd=%d)\n", fd_cliente);

    } else {
        printf("[BROKER] Mensaje desconocido de fd=%d: '%s'\n", fd_cliente, buffer);
    }

    close(fd_cliente);
    return NULL;
}

// Punto de entrada: crea el socket TCP, escucha conexiones y lanza un hilo por cliente
int main(void) {
    int fd_servidor;
    struct sockaddr_in dir_servidor, dir_cliente;
    socklen_t tam_cliente = sizeof(dir_cliente);

    fd_servidor = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_servidor < 0) { perror("socket"); exit(EXIT_FAILURE); }

    int opcion = 1;
    setsockopt(fd_servidor, SOL_SOCKET, SO_REUSEADDR, &opcion, sizeof(opcion));

    memset(&dir_servidor, 0, sizeof(dir_servidor));
    dir_servidor.sin_family      = AF_INET;
    dir_servidor.sin_addr.s_addr = INADDR_ANY;
    dir_servidor.sin_port        = htons(PUERTO_TCP);

    if (bind(fd_servidor, (struct sockaddr *)&dir_servidor, sizeof(dir_servidor)) < 0) {
        perror("bind"); exit(EXIT_FAILURE);
    }

    if (listen(fd_servidor, 10) < 0) { perror("listen"); exit(EXIT_FAILURE); }

    printf("╔══════════════════════════════════════╗\n");
    printf("║  BROKER TCP iniciado en puerto %d  ║\n", PUERTO_TCP);
    printf("╚══════════════════════════════════════╝\n");

    while (1) {
        int *fd_cliente = malloc(sizeof(int));
        if (!fd_cliente) { perror("malloc"); continue; }

        *fd_cliente = accept(fd_servidor,
                             (struct sockaddr *)&dir_cliente,
                             &tam_cliente);
        if (*fd_cliente < 0) {
            perror("accept"); free(fd_cliente); continue;
        }

        printf("[BROKER] Nueva conexión desde %s:%d\n",
               inet_ntoa(dir_cliente.sin_addr),
               ntohs(dir_cliente.sin_port));

        pthread_t hilo;
        if (pthread_create(&hilo, NULL, manejar_cliente, fd_cliente) != 0) {
            perror("pthread_create"); free(fd_cliente);
        } else {
            pthread_detach(hilo);
        }
    }

    close(fd_servidor);
    return 0;
}
