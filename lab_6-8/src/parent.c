#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <zmq.h>

#define MAX_NODES 100

typedef struct {
    int id;
    int port;
    DWORD pid;
} WorkerNode;

WorkerNode nodes[MAX_NODES];
int node_count = 0;
void *context;

int get_node_port(int id) {
    return 5555 + id;
}

WorkerNode* find_node(int id) {
    for (int i = 0; i < node_count; i++) {
        if (nodes[i].id == id) return &nodes[i];
    }
    return NULL;
}

void cmd_create(int id) {
    if (find_node(id) != NULL) {
        printf("Error: Already exists\n");
        return;
    }

    int port = get_node_port(id);
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", port);

    char cmdline[256]; // командная строка для child
    snprintf(cmdline, sizeof(cmdline), "child.exe %d %d", id, port);

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    // запуск процесса
    if (!CreateProcessA(NULL, cmdline, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("Error: Failed to start process (%lu)\n", GetLastError());
        return;
    }

    // информация об узле
    nodes[node_count].id = id;
    nodes[node_count].port = port;
    nodes[node_count].pid = pi.dwProcessId;
    node_count++;

    printf("Ok: %lu\n", pi.dwProcessId);
    
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
}

void cmd_remove(int id) {
    WorkerNode *node = find_node(id);
    if (!node) {
        printf("Error: Not found\n");
        return;
    }

    void *requester = zmq_socket(context, ZMQ_REQ); // сокет-клиент (отправляет запросы)
    int timeout = 2000;
    zmq_setsockopt(requester, ZMQ_RCVTIMEO, &timeout, sizeof(timeout)); // параметры для сокета

    char endpoint[64];
    snprintf(endpoint, sizeof(endpoint), "tcp://127.0.0.1:%d", node->port); // задали эндпоинт
    
    if (zmq_connect(requester, endpoint) != 0) { // requester подключается к эндпоинту
        printf("Error: Node does not respond\n\n");
        zmq_close(requester);
        return;
    }

    zmq_send(requester, "KILL", 4, 0); // запрос от requester к endpoint

    char reply[16];
    int size = zmq_recv(requester, reply, sizeof(reply) - 1, 0); // принимаем ответ
    
    if (size == -1) {
        printf("Error: Node does not respond\n");
    } else {
        // ответил, удаляем из массива
        printf("Ok\n");
        
        // cдвигаем элементы массива, чтобы удалить узел
        for (int i = 0; i < node_count; i++) {
            if (nodes[i].id == id) {
                for (int j = i; j < node_count - 1; j++) {
                    nodes[j] = nodes[j + 1];
                }
                node_count--;
                break;
            }
        }
    }

    zmq_close(requester);
}

typedef struct {
    int id;
    char params[2048];
} ExecTask;

// exec
DWORD WINAPI exec_thread(LPVOID arg) {
    ExecTask *task = (ExecTask*)arg;
    
    WorkerNode *node = find_node(task->id);
    if (!node) {
        printf("Error: Not found\n");
        free(task);
        return 1;
    }

    void *requester = zmq_socket(context, ZMQ_REQ);
    int timeout = 2000;
    zmq_setsockopt(requester, ZMQ_RCVTIMEO, &timeout, sizeof(timeout));

    char endpoint[64];
    snprintf(endpoint, sizeof(endpoint), "tcp://127.0.0.1:%d", node->port);

    if (zmq_connect(requester, endpoint) != 0) {
        printf("Error: Node does not respond\n");
        zmq_close(requester);
        free(task);
        return 1;
    }

    char msg[4096];
    snprintf(msg, sizeof(msg), "EXEC %s", task->params);

    zmq_send(requester, msg, strlen(msg), 0);

    char reply[256];
    int size = zmq_recv(requester, reply, sizeof(reply) - 1, 0);
    
    if (size == -1) {
        printf("Error: Node does not respond\n");
    } else {
        reply[size] = '\0';
        if (strncmp(reply, "OK ", 3) == 0) {
            // Важно: вывод из потока может перемешиваться с главным,
            // но для лабы это нормально.
            printf("Ok:%d: %s\n", task->id, reply + 3);
        } else {
            printf("Error:%d: Custom error\n", task->id);
        }
    }

    zmq_close(requester);
    free(task); // Освобождаем память, выделенную в main
    return 0;
}

void cmd_exec(int id, char *params) {
    ExecTask *task = malloc(sizeof(ExecTask));
    task->id = id;
    strncpy(task->params, params, sizeof(task->params) - 1);
    
    // Создаем поток
    HANDLE hThread = CreateThread(NULL, 0, exec_thread, task, 0, NULL);
    if (hThread) {
        CloseHandle(hThread);
    } else {
        printf("Error: Failed to create thread\n");
        free(task);
    }
}

void cmd_pingall() {
    int unavailable_ids[MAX_NODES];
    int un_count = 0;

    for (int i = 0; i < node_count; i++) {
        void *requester = zmq_socket(context, ZMQ_REQ);
        int timeout = 500; // 0.5 сек на пинг
        zmq_setsockopt(requester, ZMQ_RCVTIMEO, &timeout, sizeof(timeout));

        char endpoint[64];
        snprintf(endpoint, sizeof(endpoint), "tcp://127.0.0.1:%d", nodes[i].port);
        zmq_connect(requester, endpoint);

        zmq_send(requester, "PING", 4, 0);

        char reply[16];
        int size = zmq_recv(requester, reply, sizeof(reply) - 1, 0);
        
        if (size == -1) {
            unavailable_ids[un_count] = nodes[i].id;
            un_count++; // нерабочие ноды   
        }
        zmq_close(requester);
    }

    if (un_count == 0) {
        printf("Ok: -1\n");
    } else {
        printf("Ok: ");
        for (int i = 0; i < un_count; i++) {
            printf("%d%s", unavailable_ids[i], (i == un_count - 1) ? "\n" : ";");
        }
    }
}


int main() {
    context = zmq_ctx_new();
    printf("Control Node Started. Available commands: create, exec, pingall, exit\n");

    char line[4096];
    while (1) {
        printf("> ");
        if (!fgets(line, sizeof(line), stdin)) break;
        line[strcspn(line, "\r\n")] = '\0';

        char cmd[32];
        if (sscanf(line, "%s", cmd) != 1) continue;

        if (strcmp(cmd, "create") == 0) {
            int id, parent;
            if (sscanf(line, "%*s %d %d", &id, &parent) == 2) {
                cmd_create(id);
            }
        } else if (strcmp(cmd, "exec") == 0) {
            int id;
            char params[2048] = {0};
            if (sscanf(line, "%*s %d %[^\n]", &id, params) >= 1) {
                cmd_exec(id, params);
            }
        } else if (strcmp(cmd, "remove") == 0) {
            int id;
            if (sscanf(line, "%*s %d", &id) == 1) {
                cmd_remove(id);
            }
        } else if (strcmp(cmd, "pingall") == 0) {
            cmd_pingall();
        } else if (strcmp(cmd, "exit") == 0) {
            break;
            
        } else {
            printf("Unknown command\n");
        }
    }

    zmq_ctx_destroy(context);
    return 0;
}

// /c/Users/admin/Desktop/os_labs/os_labs/lab_6-8/src
// exec 1 4 1 1 1 1
// exec 2 5 1 2 3 4 5

// gcc parent.c -o parent.exe -lzmq

// bp ws2_32!recv ".echo ws2_32!recv; gc"
// bp ws2_32!send ".echo ws2_32!send; gc"