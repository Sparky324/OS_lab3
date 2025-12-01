#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <signal.h>
#include <sys/stat.h>

#define BUFFER_SIZE 1024
#define MAX_STRINGS 100

typedef struct {
    char input[BUFFER_SIZE];      // Входная строка
    char output[BUFFER_SIZE];     // Выходная строка (инвертированная)
    int ready_to_process;         // Флаг: 1 - данные готовы для обработки
    int processing_complete;      // Флаг: 1 - обработка завершена
    int terminate;                // Флаг: 1 - завершение процесса
} shared_memory;

shared_memory* create_or_open_shm(const char* shm_name, int create_new) {
    int fd;
    shared_memory* shm;
    
    if (create_new) {
        fd = shm_open(shm_name, O_CREAT | O_RDWR, 0666);
        if (fd == -1) {
            perror("shm_open (create) failed");
            exit(EXIT_FAILURE);
        }
        
        if (ftruncate(fd, sizeof(shared_memory)) == -1) {
            perror("ftruncate failed");
            exit(EXIT_FAILURE);
        }
    } else {
        fd = shm_open(shm_name, O_RDWR, 0666);
        if (fd == -1) {
            perror("shm_open (open) failed");
            exit(EXIT_FAILURE);
        }
    }
    
    shm = mmap(NULL, sizeof(shared_memory), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shm == MAP_FAILED) {
        perror("mmap failed");
        close(fd);
        exit(EXIT_FAILURE);
    }
    
    close(fd);
    
    if (create_new) {
        memset(shm->input, 0, BUFFER_SIZE);
        memset(shm->output, 0, BUFFER_SIZE);
        shm->ready_to_process = 0;
        shm->processing_complete = 0;
        shm->terminate = 0;
    }
    
    return shm;
}

void cleanup_shm(const char* shm_name, shared_memory* shm) {
    if (shm != NULL) {
        munmap(shm, sizeof(shared_memory));
    }
    shm_unlink(shm_name);
}

int main() {
    pid_t pid1, pid2;
    char shm_name1[256], shm_name2[256];
    shared_memory *shm1, *shm2;
    
    printf("Родительский процесс запущен (PID: %d)\n", getpid());
    
    printf("Введите имя shared memory для первого дочернего процесса: ");
    if (fgets(shm_name1, sizeof(shm_name1), stdin) == NULL) {
        perror("Ошибка чтения имени shared memory");
        exit(EXIT_FAILURE);
    }
    shm_name1[strcspn(shm_name1, "\n")] = 0;
    
    printf("Введите имя shared memory для второго дочернего процесса: ");
    if (fgets(shm_name2, sizeof(shm_name2), stdin) == NULL) {
        perror("Ошибка чтения имени shared memory");
        exit(EXIT_FAILURE);
    }
    shm_name2[strcspn(shm_name2, "\n")] = 0;
    
    shm1 = create_or_open_shm(shm_name1, 1);
    shm2 = create_or_open_shm(shm_name2, 1);
    
    pid1 = fork();
    if (pid1 == -1) {
        perror("Ошибка создания первого дочернего процесса");
        cleanup_shm(shm_name1, shm1);
        cleanup_shm(shm_name2, shm2);
        exit(EXIT_FAILURE);
    }
    
    if (pid1 == 0) {
        execl("./child1", "child1", shm_name1, NULL);
        perror("Ошибка запуска child1");
        exit(EXIT_FAILURE);
    }
    
    pid2 = fork();
    if (pid2 == -1) {
        perror("Ошибка создания второго дочернего процесса");
        cleanup_shm(shm_name1, shm1);
        cleanup_shm(shm_name2, shm2);
        exit(EXIT_FAILURE);
    }
    
    if (pid2 == 0) {
        execl("./child2", "child2", shm_name2, NULL);
        perror("Ошибка запуска child2");
        exit(EXIT_FAILURE);
    }
    
    printf("\nДочерние процессы созданы:\n");
    printf("  child1 PID: %d, shared memory: %s\n", pid1, shm_name1);
    printf("  child2 PID: %d, shared memory: %s\n", pid2, shm_name2);
    printf("\nРодительский процесс готов к приему строк.\n");
    printf("Введите строки (для завершения введите 'exit'):\n");
    
    char buffer[BUFFER_SIZE];
    int string_count = 0;
    
    while (1) {
        printf("> ");
        if (fgets(buffer, sizeof(buffer), stdin) == NULL) {
            break;
        }
        
        buffer[strcspn(buffer, "\n")] = 0;
        
        if (strcmp(buffer, "exit") == 0) {
            break;
        }
        
        string_count++;
        printf("Строка %d: '%s' (длина: %zu)\n", string_count, buffer, strlen(buffer));
        
        if (strlen(buffer) > 10) {
            printf("Отправка в child2 (длина > 10)\n");
            
            strncpy(shm2->input, buffer, BUFFER_SIZE - 1);
            shm2->input[BUFFER_SIZE - 1] = '\0';
            
            shm2->ready_to_process = 1;
            shm2->processing_complete = 0;
            
            while (shm2->processing_complete == 0) {
                sleep(1);
            }
            
            printf("Результат от child2: %s\n", shm2->output);
            
            shm2->ready_to_process = 0;
        } else {
            printf("Отправка в child1 (длина <= 10)\n");
            
            strncpy(shm1->input, buffer, BUFFER_SIZE - 1);
            shm1->input[BUFFER_SIZE - 1] = '\0';
            
            shm1->ready_to_process = 1;
            shm1->processing_complete = 0;
            
            while (shm1->processing_complete == 0) {
                sleep(1);
            }
            
            printf("Результат от child1: %s\n", shm1->output);
            
            shm1->ready_to_process = 0;
        }
    }
    
    printf("\nОтправка сигналов завершения дочерним процессам...\n");
    
    shm1->terminate = 1;
    shm2->terminate = 1;
    
    shm1->ready_to_process = 1;
    shm2->ready_to_process = 1;
    
    waitpid(pid1, NULL, 0);
    waitpid(pid2, NULL, 0);
    
    cleanup_shm(shm_name1, shm1);
    cleanup_shm(shm_name2, shm2);
    
    printf("\nОбработано строк: %d\n", string_count);
    printf("Родительский процесс завершен.\n");
    
    return 0;
}