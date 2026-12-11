#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zmq.h>
#include <windows.h>

int main(int argc, char *args[]) { // 0 - child.exe, 1 - id, 2 - port
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <node_id> <port>\n", args[0]);
        return 1;
    }

    int node_id = atoi(args[1]);
    char endpoint[64];
    snprintf(endpoint, sizeof(endpoint), "tcp://*:%s", args[2]);

    void *context = zmq_ctx_new();
    void *responder = zmq_socket(context, ZMQ_REP); // Reply - сервер
    if (zmq_bind(responder, endpoint) != 0) { // привязываем к эндпоинту
        perror("zmq_bind");
        return 1;
    }

    printf("[Node %d] Started on port %s. Waiting for tasks...\n", node_id, args[2]);
    fflush(stdout);

    while (1) {
        char buffer[4096];
        int size = zmq_recv(responder, buffer, sizeof(buffer) - 1, 0);
        if (size == -1) break;
        buffer[size] = '\0';

        // PING
        if (strncmp(buffer, "PING", 4) == 0) {
            zmq_send(responder, "OK", 2, 0);
            continue;
        }

        // KILL
        if (strncmp(buffer, "KILL", 4) == 0) {
            zmq_send(responder, "OK", 2, 0);
            break; // завершаемся
        }

        // EXEC
        if (strncmp(buffer, "EXEC", 4) == 0) {
            char *token = strtok(buffer, " "); // пропустить EXEC
            token = strtok(NULL, " "); // получить n
            int n = atoi(token);

            int sum = 0;
            for (int i = 0; i < n; i++) {
                token = strtok(NULL, " ");
                if (token) {
                    sum += atoi(token);
                }
            }

            Sleep(1500); // для видимости асинхронности

            char reply[64];
            snprintf(reply, sizeof(reply), "OK %d", sum);
            zmq_send(responder, reply, strlen(reply), 0);
        }
    }

    zmq_close(responder);
    zmq_ctx_destroy(context);
    return 0;
}

// gcc child.c -o child.exe -lzmq