#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>

#define BUFFER_SIZE 1024

typedef struct {
    char input[BUFFER_SIZE];
    char output[BUFFER_SIZE]; 
    int ready_to_process;
    int processing_complete;
    int terminate; 
} shared_memory;

void invert_string(char* str) {
    if (str == NULL) return;
    
    int len = strlen(str);
    for (int i = 0; i < len / 2; i++) {
        char temp = str[i];
        str[i] = str[len - i - 1];
        str[len - i - 1] = temp;
    }
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Использование: %s <shm_name>\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    
    char* shm_name = argv[1];
    printf("Дочерний процесс 2 запущен (PID: %d)\n", getpid());
    printf("Используется shared memory: %s\n", shm_name);
    
    int fd = shm_open(shm_name, O_RDWR, 0666);
    if (fd == -1) {
        perror("child2: shm_open failed");
        exit(EXIT_FAILURE);
    }
    
    struct stat sb;
    if (fstat(fd, &sb) == -1) {
        perror("child2: fstat failed");
        close(fd);
        exit(EXIT_FAILURE);
    }
    
    shared_memory* shm = mmap(NULL, sizeof(shared_memory), 
                              PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shm == MAP_FAILED) {
        perror("child2: mmap failed");
        close(fd);
        exit(EXIT_FAILURE);
    }
    
    close(fd);
    
    while (1) {
        if (shm->terminate) {
            printf("child2: получен сигнал завершения\n");
            break;
        }
        
        if (shm->ready_to_process) {
            printf("child2: получена строка для обработки: %s\n", shm->input);
            
            char temp[BUFFER_SIZE];
            strncpy(temp, shm->input, BUFFER_SIZE - 1);
            temp[BUFFER_SIZE - 1] = '\0';
            
            invert_string(temp);
            
            strncpy(shm->output, temp, BUFFER_SIZE - 1);
            shm->output[BUFFER_SIZE - 1] = '\0';
            
            printf("child2: результат инвертирования: %s\n", shm->output);
            
            shm->processing_complete = 1;
            
            shm->ready_to_process = 0;
        }
        
        sleep(1);
    }
    
    munmap(shm, sizeof(shared_memory));
    
    printf("Дочерний процесс 2 завершен\n");
    return 0;
}