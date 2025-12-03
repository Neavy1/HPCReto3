#include <stdio.h>
#include <stdlib.h>
#include <mpi.h>
#include <time.h>

// Tamaño total de la carretera (N)
//#define ROAD_SIZE 100000 
// Número de iteraciones
#define ITERATIONS 5000 
// Densidad inicial de tráfico (0.0 a 1.0)
#define DENSITY 0.4

// Función para inicializar la carretera (Solo el rank 0 lo hace o cada uno su parte)
void init_road(int *road, int local_n, int rank) {
    srand(time(NULL) + rank); // Semilla diferente por proceso
    for (int i = 1; i <= local_n; i++) {
        road[i] = (rand() / (double)RAND_MAX) < DENSITY ? 1 : 0;
    }
}

void print_road(int *road, int local_n, int rank, int size) {
    // Nota: Imprimir en paralelo es desordenado, esto es solo para debug en N pequeños
    int *buffer = NULL;
    if (rank == 0) buffer = (int*)malloc(ROAD_SIZE * sizeof(int));
    
    // Recolectar datos (solo parte interna, saltando ghost cells)
    MPI_Gather(&road[1], local_n, MPI_INT, buffer, local_n, MPI_INT, 0, MPI_COMM_WORLD);
    
    if (rank == 0) {
        printf("Iteración: ");
        for (int i = 0; i < ROAD_SIZE; i++) printf("%d", buffer[i]);
        printf("\n");
        free(buffer);
    }
}

MPI_Init(&argc, &argv);
    // ... (resto de inicializaciones)

    // AÑADIR ESTO PARA LEER ARGUMENTOS
    if (argc > 1) {
        ROAD_SIZE = atoi(argv[1]);
    }
    
    // IMPORTANTE: Asegúrate de que esta validación esté DESPUÉS de actualizar ROAD_SIZE
    if (ROAD_SIZE % size != 0) { 
        if (rank == 0) printf("Error: ROAD_SIZE (%d) debe ser divisible por %d procesos.\n", ROAD_SIZE, size);
        MPI_Finalize();
        return 1;
    }

int main(int argc, char *argv[]) {
    int rank, size;
    // Variables para profiling
    double start_total, end_total, start_comp, total_comp = 0, start_comm, total_comm = 0;

    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    start_total = MPI_Wtime();

    // Dividir el dominio 
    if (ROAD_SIZE % size != 0) {
        if (rank == 0) printf("Error: ROAD_SIZE debe ser divisible por el número de procesos.\n");
        MPI_Finalize();
        return 1;
    }

    int local_n = ROAD_SIZE / size;

    // Arrays locales. Tamaño + 2 para las celdas fantasma (0 y local_n+1)
    int *old_road = (int*)calloc(local_n + 2, sizeof(int));
    int *new_road = (int*)calloc(local_n + 2, sizeof(int));

    init_road(old_road, local_n, rank);

    // Vecinos (Izquierda y Derecha) con condiciones periódicas [cite: 14]
    int left = (rank - 1 + size) % size;
    int right = (rank + 1) % size;

    long total_moved_cars = 0;
    long total_cars_simulation = 0;

    // Contar total de carros iniciales (para calcular velocidad media global)
    int local_cars = 0;
    for(int i=1; i<=local_n; i++) local_cars += old_road[i];
    MPI_Allreduce(&local_cars, &total_cars_simulation, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD);


    // --- BUCLE PRINCIPAL ---
    for (int t = 0; t < ITERATIONS; t++) {
        
        // 1. COMUNICACIÓN (Ghost Cells)
        start_comm = MPI_Wtime();
        
        // Intercambio de fronteras:
        // Enviar mi celda 1 a la Izquierda (se convierte en la N+1 del vecino izq)
        // Recibir de la Derecha en mi celda local_n+1
        // Enviar mi celda local_n a la Derecha (se convierte en la 0 del vecino der)
        // Recibir de la Izquierda en mi celda 0
        
        // Usamos Sendrecv para evitar Deadlocks 
        MPI_Sendrecv(&old_road[1], 1, MPI_INT, left, 10,
                     &old_road[local_n+1], 1, MPI_INT, right, 10,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);

        MPI_Sendrecv(&old_road[local_n], 1, MPI_INT, right, 20,
                     &old_road[0], 1, MPI_INT, left, 20,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);
                     
        total_comm += (MPI_Wtime() - start_comm);

        // 2. CÓMPUTO (Actualización) [cite: 7]
        start_comp = MPI_Wtime();
        int local_moved = 0;

        for (int i = 1; i <= local_n; i++) {
            if (old_road[i] == 1) { // Si hay un carro
                if (old_road[i+1] == 0) {
                    new_road[i] = 0; // Se mueve
                    local_moved++;
                } else {
                    new_road[i] = 1; // Se queda bloqueado
                }
            } else { // Si está vacío
                if (old_road[i-1] == 1) {
                    new_road[i] = 1; // Un carro entra desde atrás
                } else {
                    new_road[i] = 0; // Sigue vacío
                }
            }
        }
        
        // Intercambiar punteros para el siguiente paso
        int *temp = old_road;
        old_road = new_road;
        new_road = temp;

        total_comp += (MPI_Wtime() - start_comp);

        // 3. CALCULO DE VELOCIDAD (Opcional por iteración o al final)
        // [cite: 12] Velocidad = carros que se movieron / total de carros
        // Hacemos una reducción para sumar los movimientos de todos los procesos
        /* Nota: Hacer Allreduce en cada iteración es costoso. 
           Para profiling puro a veces se omite, pero el ejercicio lo pide.
        */
        long global_moved = 0;
        start_comm = MPI_Wtime();
        MPI_Reduce(&local_moved, &global_moved, 1, MPI_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
        total_comm += (MPI_Wtime() - start_comm);
        
        // Solo el rank 0 calcula/imprime velocidad promedio ocasionalmente
        if (rank == 0 && t % 1000 == 0) {
            double velocity = (double)global_moved / total_cars_simulation;
            printf("Iteración %d - Velocidad Media: %f\n", t, velocity);
        }
    }

    end_total = MPI_Wtime();

    if (rank == 0) {
        printf("------------------------------------------------\n");
        printf("RESULTADOS FINALES (Procesos: %d, Tamaño: %d)\n", size, ROAD_SIZE);
        printf("Tiempo Total: %f seg\n", end_total - start_total);
        printf("Tiempo Cómputo (Rank 0): %f seg\n", total_comp);
        printf("Tiempo Comunicación (Rank 0): %f seg\n", total_comm);
        printf("Eficiencia paralela dependerá del ratio Cómputo/Comunicación.\n");
        printf("------------------------------------------------\n");
    }

    free(old_road);
    free(new_road);
    MPI_Finalize();
    return 0;
}
