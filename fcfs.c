#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#ifdef _WIN32
#include <windows.h>
#define TICK_DELAY() Sleep(1000)
#else
#include <unistd.h>
#define TICK_DELAY() sleep(1)
#endif

#define HASH_SIZE 1013
#define NAME_SIZE 50
#define INPUT_SIZE 256

typedef enum {
    NEW,
    READY,
    RUNNING,
    WAITING,
    TERMINATED
} ProcessState;

typedef struct {
    char name[NAME_SIZE];

    int pid;
    int burst_time;
    int io_start;
    int io_duration;

    ProcessState state;

    int cpu_executed;
    int io_remaining;
    int io_time;

    int completion_time;

    bool killed;
    int kill_time;

} PCB;

typedef struct HashNode {
    int pid;
    PCB *process;
    struct HashNode *next;
} HashNode;

typedef struct {
    HashNode *buckets[HASH_SIZE];
} HashMap;

unsigned int hashFunction(int pid)
{
    return (unsigned int)pid % HASH_SIZE;
}

void initializeHashMap(HashMap *map)
{
    for (int i = 0; i < HASH_SIZE; i++) {
        map->buckets[i] = NULL;
    }
}

PCB *getProcess(HashMap *map, int pid)
{
    unsigned int index = hashFunction(pid);

    HashNode *current = map->buckets[index];

    while (current != NULL) {

        if (current->pid == pid) {
            return current->process;
        }

        current = current->next;
    }

    return NULL;
}

bool insertProcess(HashMap *map, PCB *process)
{
    if (getProcess(map, process->pid) != NULL) {
        return false;
    }

    unsigned int index = hashFunction(process->pid);

    HashNode *newNode = malloc(sizeof(HashNode));

    if (newNode == NULL) {
        return false;
    }

    newNode->pid = process->pid;
    newNode->process = process;

    newNode->next = map->buckets[index];

    map->buckets[index] = newNode;

    return true;
}

void destroyHashMap(HashMap *map)
{
    for (int i = 0; i < HASH_SIZE; i++) {

        HashNode *current = map->buckets[i];

        while (current != NULL) {

            HashNode *temp = current;

            current = current->next;

            free(temp);
        }

        map->buckets[i] = NULL;
    }
}

typedef struct QueueNode {
    PCB *process;
    struct QueueNode *next;
} QueueNode;

typedef struct {
    QueueNode *front;
    QueueNode *rear;
    int size;
} Queue;

void initializeQueue(Queue *queue)
{
    queue->front = NULL;
    queue->rear = NULL;
    queue->size = 0;
}

bool isEmpty(Queue *queue)
{
    return queue->front == NULL;
}

bool enqueue(Queue *queue, PCB *process)
{
    QueueNode *newNode = malloc(sizeof(QueueNode));

    if (newNode == NULL) {
        return false;
    }

    newNode->process = process;
    newNode->next = NULL;

    if (isEmpty(queue)) {
        queue->front = newNode;
        queue->rear = newNode;
    }
    else {
        queue->rear->next = newNode;
        queue->rear = newNode;
    }

    queue->size++;

    return true;
}

PCB *dequeue(Queue *queue)
{
    if (isEmpty(queue)) {
        return NULL;
    }

    QueueNode *temp = queue->front;

    PCB *process = temp->process;

    queue->front = queue->front->next;

    if (queue->front == NULL) {
        queue->rear = NULL;
    }

    free(temp);

    queue->size--;

    return process;
}

bool removeProcess(Queue *queue, PCB *process)
{
    QueueNode *current = queue->front;
    QueueNode *previous = NULL;

    while (current != NULL) {

        if (current->process == process) {

            if (previous == NULL) {
                queue->front = current->next;
            }
            else {
                previous->next = current->next;
            }

            if (queue->rear == current) {
                queue->rear = previous;
            }

            free(current);

            queue->size--;

            return true;
        }

        previous = current;
        current = current->next;
    }

    return false;
}

void destroyQueue(Queue *queue)
{
    while (!isEmpty(queue)) {
        dequeue(queue);
    }
}

typedef struct {
    int pid;
    int kill_time;
} KillEvent;

PCB **allProcesses = NULL;

int processCount = 0;
int processCapacity = 0;

bool addProcessToStorage(PCB *process)
{
    if (processCount == processCapacity) {

        int newCapacity = (processCapacity == 0)
                          ? 10 : processCapacity * 2;

        PCB **temp = realloc(
            allProcesses,
            newCapacity * sizeof(PCB *)
        );

        if (temp == NULL) {
            return false;
        }

        allProcesses = temp;
        processCapacity = newCapacity;
    }

    allProcesses[processCount++] = process;

    return true;
}

KillEvent *killEvents = NULL;

int killCount = 0;
int killCapacity = 0;

bool addKillEvent(int pid, int killTime)
{
    if (killCount == killCapacity) {

        int newCapacity = (killCapacity == 0)
                          ? 10 : killCapacity * 2;

        KillEvent *temp = realloc(
            killEvents,
            newCapacity * sizeof(KillEvent)
        );

        if (temp == NULL) {
            return false;
        }

        killEvents = temp;
        killCapacity = newCapacity;
    }

    killEvents[killCount].pid = pid;
    killEvents[killCount].kill_time = killTime;

    killCount++;

    return true;
}

bool readInput(HashMap *map, Queue *readyQueue)
{
    char line[INPUT_SIZE];

    while (fgets(line, sizeof(line), stdin) != NULL) {

        char first[NAME_SIZE];

        if (sscanf(line, "%49s", first) != 1) {
            continue;
        }

        if (strcmp(first, "KILL") == 0) {

            int pid, killTime;
            char extra;

            if (sscanf(line, " %*s %d %d %c",
                       &pid, &killTime, &extra) != 2) {
                fprintf(stderr, "Invalid KILL input: %s", line);
                return false;
            }

            if (killTime < 0 ||
                !addKillEvent(pid, killTime)) {
                fprintf(stderr, "Invalid KILL event or memory error.\n");
                return false;
            }
        }

        else {

            char name[NAME_SIZE];
            int pid, burst, ioStart, ioDuration;
            char extra;

            if (sscanf(line,
                       " %49s %d %d %d %d %c",
                       name, &pid, &burst,
                       &ioStart, &ioDuration, &extra) != 5) {

                fprintf(stderr, "Invalid process input: %s", line);
                return false;
            }

            if (burst <= 0 ||
                ioStart < 0 ||
                ioDuration < 0) {

                fprintf(stderr, "Invalid process values.\n");
                return false;
            }

            PCB *process = malloc(sizeof(PCB));

            if (process == NULL) {
                return false;
            }

            strcpy(process->name, name);

            process->pid = pid;
            process->burst_time = burst;
            process->io_start = ioStart;
            process->io_duration = ioDuration;

            process->state = READY;

            process->cpu_executed = 0;
            process->io_remaining = 0;
            process->io_time = 0;

            process->completion_time = -1;

            process->killed = false;
            process->kill_time = -1;

            if (!insertProcess(map, process)) {
                fprintf(stderr, "Duplicate PID or memory error: %d\n", pid);
                free(process);
                return false;
            }

            if (!addProcessToStorage(process)) {
                return false;
            }

            if (!enqueue(readyQueue, process)) {
                return false;
            }
        }
    }

    return true;
}

void terminateProcess(
    PCB *process,
    int time,
    bool killed,
    Queue *terminatedQueue,
    int *terminatedCount
)
{
    process->state = TERMINATED;

    process->completion_time = time;

    process->killed = killed;

    if (killed) {
        process->kill_time = time;
    }

    enqueue(terminatedQueue, process);

    (*terminatedCount)++;
}

void applyKillEvents(
    int currentTime,
    HashMap *map,
    Queue *readyQueue,
    Queue *waitingQueue,
    Queue *terminatedQueue,
    PCB **runningProcess,
    int *terminatedCount
)
{
    for (int i = 0; i < killCount; i++) {

        if (killEvents[i].kill_time != currentTime) {
            continue;
        }

        int pid = killEvents[i].pid;

        PCB *process = getProcess(map, pid);

        if (process == NULL) {
            printf("Warning: PID %d does not exist.\n", pid);
            continue;
        }

        if (process->state == TERMINATED) {
            continue;
        }

        if (process->state == READY) {
            removeProcess(readyQueue, process);
        }

        else if (process->state == WAITING) {
            removeProcess(waitingQueue, process);
        }

        else if (process->state == RUNNING) {
            *runningProcess = NULL;
        }

        printf("[Time %d] Process %s (PID %d) killed.\n",
               currentTime, process->name, process->pid);

        terminateProcess(
            process,
            currentTime,
            true,
            terminatedQueue,
            terminatedCount
        );
    }
}

PCB *scheduleProcess(Queue *readyQueue)
{
    PCB *process = dequeue(readyQueue);

    if (process != NULL) {
        process->state = RUNNING;

        printf("[Scheduler] PID %d (%s) selected.\n",
               process->pid, process->name);
    }

    return process;
}

bool updateIO(
    Queue *waitingQueue,
    Queue *readyQueue,
    int currentTime
)
{
    QueueNode *current = waitingQueue->front;
    QueueNode *previous = NULL;

    while (current != NULL) {

        PCB *process = current->process;

        process->io_remaining--;
        process->io_time++;

        if (process->io_remaining == 0) {

            QueueNode *temp = current;

            if (previous == NULL) {
                waitingQueue->front = current->next;
            }
            else {
                previous->next = current->next;
            }

            if (waitingQueue->rear == current) {
                waitingQueue->rear = previous;
            }

            current = current->next;

            waitingQueue->size--;

            free(temp);

            process->state = READY;

            if (!enqueue(readyQueue, process)) {
                return false;
            }

            printf("[Time %d] PID %d (%s) completed I/O.\n",
                   currentTime + 1,
                   process->pid,
                   process->name);
        }
        else {
            previous = current;
            current = current->next;
        }
    }

    return true;
}

void runScheduler(
    Queue *readyQueue,
    Queue *waitingQueue,
    Queue *terminatedQueue,
    HashMap *map
)
{
    int currentTime = 0;

    int terminatedCount = 0;

    PCB *runningProcess = NULL;

    printf("\n========== FCFS SCHEDULER STARTED ==========\n");

    while (terminatedCount < processCount) {

        applyKillEvents(
            currentTime,
            map,
            readyQueue,
            waitingQueue,
            terminatedQueue,
            &runningProcess,
            &terminatedCount
        );

        if (runningProcess == NULL) {

            runningProcess = scheduleProcess(readyQueue);
        }

        if (runningProcess != NULL) {

            runningProcess->cpu_executed++;

            printf("[Time %d] PID %d (%s) executing: %d/%d\n",
                   currentTime,
                   runningProcess->pid,
                   runningProcess->name,
                   runningProcess->cpu_executed,
                   runningProcess->burst_time);
        }
        else {
            printf("[Time %d] CPU is IDLE.\n", currentTime);
        }

        if (!updateIO(waitingQueue, readyQueue, currentTime)) {
            fprintf(stderr, "Memory allocation failed during I/O update.\n");
            exit(EXIT_FAILURE);
        }

        if (runningProcess != NULL) {

            PCB *process = runningProcess;

            if (process->cpu_executed >= process->burst_time) {

                printf("[Time %d] PID %d (%s) completed execution.\n",
                       currentTime + 1,
                       process->pid,
                       process->name);

                terminateProcess(
                    process,
                    currentTime + 1,
                    false,
                    terminatedQueue,
                    &terminatedCount
                );

                runningProcess = NULL;
            }

            else if (
                process->io_duration > 0 &&
                process->io_start > 0 &&
                process->cpu_executed == process->io_start
            ) {

                process->state = WAITING;

                process->io_remaining = process->io_duration;

                enqueue(waitingQueue, process);

                printf("[Time %d] PID %d (%s) moved to Waiting Queue.\n",
                       currentTime + 1,
                       process->pid,
                       process->name);

                runningProcess = NULL;
            }
        }

        TICK_DELAY();
        currentTime++;
    }

    printf("\n========== ALL PROCESSES TERMINATED ==========\n");
}

void displayResults(Queue *terminatedQueue)
{
    printf("\n================ FINAL RESULTS ================\n");

    printf("%-8s %-12s %-8s %-8s %-12s %-10s\n",
           "PID",
           "Name",
           "CPU",
           "IO",
           "Turnaround",
           "Waiting");

    printf("---------------------------------------------------------------\n");

    QueueNode *current = terminatedQueue->front;

    while (current != NULL) {

        PCB *process = current->process;

        if (process->killed) {

            printf("%-8d %-12s %-8d %-8d KILLED at %-3d -\n",
                   process->pid,
                   process->name,
                   process->burst_time,
                   process->io_time,
                   process->kill_time);
        }
        else {

            int turnaround =
                process->completion_time;

            int waiting =
                turnaround - process->burst_time;

            printf("%-8d %-12s %-8d %-8d %-12d %-10d\n",
                   process->pid,
                   process->name,
                   process->burst_time,
                   process->io_time,
                   turnaround,
                   waiting);
        }

        current = current->next;
    }
}

void cleanup(
    HashMap *map,
    Queue *readyQueue,
    Queue *waitingQueue,
    Queue *terminatedQueue
)
{
    destroyQueue(readyQueue);
    destroyQueue(waitingQueue);
    destroyQueue(terminatedQueue);

    destroyHashMap(map);

    for (int i = 0; i < processCount; i++) {
        free(allProcesses[i]);
    }

    free(allProcesses);
    free(killEvents);
}

int main(void)
{
    HashMap map;

    Queue readyQueue;
    Queue waitingQueue;
    Queue terminatedQueue;

    initializeHashMap(&map);

    initializeQueue(&readyQueue);
    initializeQueue(&waitingQueue);
    initializeQueue(&terminatedQueue);

    printf("Enter process details and KILL events.\n");
    printf("Press Ctrl+D (Linux) or Ctrl+Z (Windows) to finish input.\n\n");

    if (!readInput(&map, &readyQueue)) {

        fprintf(stderr, "Input processing failed.\n");

        cleanup(
            &map,
            &readyQueue,
            &waitingQueue,
            &terminatedQueue
        );

        return EXIT_FAILURE;
    }

    if (processCount == 0) {

        printf("No processes entered.\n");

        cleanup(
            &map,
            &readyQueue,
            &waitingQueue,
            &terminatedQueue
        );

        return EXIT_SUCCESS;
    }

    printf("\nTotal processes: %d\n", processCount);
    printf("Total KILL events: %d\n", killCount);

    runScheduler(
        &readyQueue,
        &waitingQueue,
        &terminatedQueue,
        &map
    );

    displayResults(&terminatedQueue);

    cleanup(
        &map,
        &readyQueue,
        &waitingQueue,
        &terminatedQueue
    );

    return EXIT_SUCCESS;
}
