
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

typedef int (*ptrFunc)(void);

typedef struct {
    char * name;
    int time;
    ptrFunc func;
    int retries; // Runs so far, for return values 1-14
}process;

#define BUFFERSIZE  10
process buffer[BUFFERSIZE];

int start=0, end=0;

void addProc(process newProcess) {
    if (((end + 1) % BUFFERSIZE) != start) {
        buffer[end].name = strdup(newProcess.name); // Own copy of the name, freed when the process finishes
        buffer[end].time = newProcess.time;
        buffer[end].func = newProcess.func;
        buffer[end].retries = 0;
        end = (end + 1) % BUFFERSIZE;
    } else {
        printf("Buffer cheio, processo %s não adicionado.\n", newProcess.name);
    }
}

void removeProc (void){
    if (start != end){
        int result = buffer[start].func(); // 0 = done, 1-14 = run that many times, 15 = run forever
        if (result == 0) {
            printf("Processo %s concluído.\n", buffer[start].name);
            free(buffer[start].name);
            start = (start + 1) % BUFFERSIZE; // Remove it from the buffer
        } else if (result >= 1 && result <= 14) {
            // Stays at the head of the buffer until it has run 'result' times
            buffer[start].retries += 1;
            if (buffer[start].retries >= result) {
                printf("Processo %s concluído após %d execuções.\n", buffer[start].name, buffer[start].retries);
                free(buffer[start].name);
                start = (start + 1) % BUFFERSIZE; // Remove it from the buffer
            } else {
                printf("Processo %s reagendado, tentativas restantes: %d.\n", buffer[start].name, result - buffer[start].retries);
            }
        } else if (result == 15) {
            // Never leaves the head of the buffer
            printf("Processo %s será executado indefinidamente.\n", buffer[start].name);
        } else {
            printf("Erro desconhecido no processo %s.\n", buffer[start].name);
        }
    } else {
        printf("Nenhum processo para remover.\n");
    }
}

int func1(void) { printf("Executando func1\n"); return 0; }
int func2(void) { printf("Executando func2\n"); return 2; } // Will run twice before concluding
int func3(void) { printf("Executando func3\n"); return 15; } // Will run indefinitely

void main (void){
  process p1 = {"Processo 1", 1, func1};
  process p2 = {"Processo 2", 2, func2};
  process p3 = {"Processo 3", 3, func3};

  addProc(p1);
  addProc(p2);
  addProc(p3);

  // p2 runs twice, so the fourth call reaches p3
  removeProc();
  removeProc();
  removeProc();
  removeProc();
}
