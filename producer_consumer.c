#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdbool.h>
#include <limits.h>

#define MAX_ELEMENTS 100000
#define MAX_PRODUCERS 10
#define MAX_CONSUMERS 10
#define MAX_CAPACITY 1000

typedef struct {
    int *buffer;
    int capacity;
    int front;
    int rear;
    int count;

    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;

} CircularBuffer;

typedef struct {
    int *values;
    int start;
    int end;

} ProducerArgs;

CircularBuffer sharedBuffer;

int totalConsumed = 0;
long long totalSum = 0;

bool productionCompleted = false;

void initializeBuffer(int capacity)
{
    sharedBuffer.buffer = malloc(capacity * sizeof(int));

    if (sharedBuffer.buffer == NULL)
    {
        fprintf(stderr, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }

    sharedBuffer.capacity = capacity;
    sharedBuffer.front = 0;
    sharedBuffer.rear = 0;
    sharedBuffer.count = 0;

    if (pthread_mutex_init(&sharedBuffer.mutex, NULL) != 0)
    {
        free(sharedBuffer.buffer);
        exit(EXIT_FAILURE);
    }

    if (pthread_cond_init(&sharedBuffer.not_full, NULL) != 0)
    {
        pthread_mutex_destroy(&sharedBuffer.mutex);
        free(sharedBuffer.buffer);
        exit(EXIT_FAILURE);
    }

    if (pthread_cond_init(&sharedBuffer.not_empty, NULL) != 0)
    {
        pthread_cond_destroy(&sharedBuffer.not_full);
        pthread_mutex_destroy(&sharedBuffer.mutex);
        free(sharedBuffer.buffer);
        exit(EXIT_FAILURE);
    }
}

void insert(int value)
{
    pthread_mutex_lock(&sharedBuffer.mutex);

    while (sharedBuffer.count == sharedBuffer.capacity)
    {
        pthread_cond_wait(&sharedBuffer.not_full,
                          &sharedBuffer.mutex);
    }

    sharedBuffer.buffer[sharedBuffer.rear] = value;

    sharedBuffer.rear =
        (sharedBuffer.rear + 1) % sharedBuffer.capacity;

    sharedBuffer.count++;

    pthread_cond_signal(&sharedBuffer.not_empty);

    pthread_mutex_unlock(&sharedBuffer.mutex);
}

int removeItem(void)
{
    pthread_mutex_lock(&sharedBuffer.mutex);

    while (sharedBuffer.count == 0 && !productionCompleted)
    {
        pthread_cond_wait(&sharedBuffer.not_empty,
                          &sharedBuffer.mutex);
    }

    if (sharedBuffer.count == 0 && productionCompleted)
    {
        pthread_mutex_unlock(&sharedBuffer.mutex);
        return -1;
    }

    int value = sharedBuffer.buffer[sharedBuffer.front];

    sharedBuffer.front =
        (sharedBuffer.front + 1) % sharedBuffer.capacity;

    sharedBuffer.count--;

    pthread_cond_signal(&sharedBuffer.not_full);

    pthread_mutex_unlock(&sharedBuffer.mutex);

    return value;
}

void *produce(void *arg)
{
    ProducerArgs *producer = (ProducerArgs *)arg;

    for (int i = producer->start; i < producer->end; i++)
    {
        insert(producer->values[i]);
    }

    return NULL;
}

void *consume(void *arg)
{
    (void)arg;

    while (true)
    {
        int value = removeItem();

        if (value == -1)
        {
            break;
        }

        pthread_mutex_lock(&sharedBuffer.mutex);

        totalConsumed++;
        totalSum += value;

        pthread_mutex_unlock(&sharedBuffer.mutex);
    }

    return NULL;
}

void finishProduction(void)
{
    pthread_mutex_lock(&sharedBuffer.mutex);

    productionCompleted = true;

    pthread_cond_broadcast(&sharedBuffer.not_empty);

    pthread_mutex_unlock(&sharedBuffer.mutex);
}

void destroyBuffer(void)
{
    pthread_mutex_destroy(&sharedBuffer.mutex);

    pthread_cond_destroy(&sharedBuffer.not_full);
    pthread_cond_destroy(&sharedBuffer.not_empty);

    free(sharedBuffer.buffer);

    sharedBuffer.buffer = NULL;
}

bool readInteger(int *result)
{
    char token[64];
    char *end;

    if (scanf("%63s", token) != 1)
    {
        return false;
    }

    long long value = strtoll(token, &end, 10);

    if (end == token || *end != '\0')
    {
        return false;
    }

    if (value < INT_MIN || value > INT_MAX)
    {
        return false;
    }

    *result = (int)value;

    return true;
}

int main(void)
{
    int N, P, C, S;

    if (!readInteger(&N) || !readInteger(&P) || !readInteger(&C) || !readInteger(&S))
    {
        fprintf(stderr, "Invalid input\n");
        return EXIT_FAILURE;
    }

    if (N < 1 || N > MAX_ELEMENTS || P < 1 || P > MAX_PRODUCERS || C < 1 || C > MAX_CONSUMERS || S < 1 || S > MAX_CAPACITY)
    {
        fprintf(stderr, "Input out of range\n");
        return EXIT_FAILURE;
    }

    int *values = malloc(N * sizeof(int));

    if (values == NULL)
    {
        fprintf(stderr, "Memory allocation failed\n");
        return EXIT_FAILURE;
    }

    for (int i = 0; i < N; i++)
    {
        if (!readInteger(&values[i]) || values[i] <= 0)
        {
            fprintf(stderr, "Invalid element\n");
            free(values);
            return EXIT_FAILURE;
        }
    }

    initializeBuffer(S);

    pthread_t producers[MAX_PRODUCERS];
    pthread_t consumers[MAX_CONSUMERS];

    ProducerArgs args[MAX_PRODUCERS];

    int createdProducers = 0;
    int createdConsumers = 0;

    for (int i = 0; i < C; i++)
    {
        if (pthread_create(&consumers[i], NULL,
                           consume, NULL) != 0)
        {
            fprintf(stderr, "Consumer creation failed\n");

            finishProduction();

            for (int j = 0; j < createdConsumers; j++)
            {
                pthread_join(consumers[j], NULL);
            }

            destroyBuffer();
            free(values);

            return EXIT_FAILURE;
        }

        createdConsumers++;
    }

    int base = N / P;
    int remainder = N % P;
    int start = 0;

    for (int i = 0; i < P; i++)
    {
        int elements = base;

        if (i < remainder)
        {
            elements++;
        }

        args[i].values = values;
        args[i].start = start;
        args[i].end = start + elements;

        start = args[i].end;
    }

    for (int i = 0; i < P; i++)
    {
        if (pthread_create(&producers[i], NULL,
                           produce, &args[i]) != 0)
        {
            fprintf(stderr, "Producer creation failed\n");

            for (int j = 0; j < createdProducers; j++)
            {
                pthread_join(producers[j], NULL);
            }

            finishProduction();

            for (int j = 0; j < createdConsumers; j++)
            {
                pthread_join(consumers[j], NULL);
            }

            destroyBuffer();
            free(values);

            return EXIT_FAILURE;
        }

        createdProducers++;
    }

    for (int i = 0; i < P; i++)
    {
        pthread_join(producers[i], NULL);
    }

    finishProduction();

    for (int i = 0; i < C; i++)
    {
        pthread_join(consumers[i], NULL);
    }

    printf("Total elements consumed: %d\n", totalConsumed);
    printf("Sum of elements: %lld\n", totalSum);

    destroyBuffer();

    free(values);

    return EXIT_SUCCESS;
}
