#!/bin/bash

# Nombre del archivo de salida
OUTPUT="benchmark_results.csv"

# Escribir cabecera del CSV
echo "Procesos,Tamano,TiempoTotal,TiempoComputo,TiempoComunicacion" > $OUTPUT

# Definir los escenarios
# Tamaños: 120,000 (Pequeño), 1,200,000 (Medio), 12,000,000 (Grande)
# Usamos múltiplos de 12 para que sea divisible por 1, 2, 3 y 4 fácilmente.
SIZES=(120000 1200000 12000000)

# Número de procesos a probar (Ajusta según los núcleos de tu PC, ej: 1 2 4)
PROCS=(1 2 4)

echo "Iniciando Benchmark..."
echo "----------------------"

for N in "${SIZES[@]}"; do
    for P in "${PROCS[@]}"; do
        echo "Ejecutando: Tamaño=$N con $P Procesos..."
        
        # Ejecutamos y capturamos la salida
        # Usamos grep y awk para filtrar solo los números que nos interesan de tu printf final
        
        # Nota: --oversubscribe permite ejecutar más procesos que núcleos físicos si es necesario
        RESULT=$(mpirun --oversubscribe -np $P ./traffic_sim $N)
        
        # Extraer tiempos usando magia de bash/grep (Asumiendo que tu código imprime en el formato anterior)
        # Buscamos las líneas específicas y sacamos el número
        TOTAL=$(echo "$RESULT" | grep "Tiempo Total:" | awk '{print $3}')
        COMP=$(echo "$RESULT" | grep "Tiempo Cómputo (Rank 0):" | awk '{print $5}')
        COMM=$(echo "$RESULT" | grep "Tiempo Comunicación (Rank 0):" | awk '{print $5}')
        
        # Guardar en CSV
        echo "$P,$N,$TOTAL,$COMP,$COMM" >> $OUTPUT
    done
done

echo "----------------------"
echo "Benchmark finalizado. Datos guardados en $OUTPUT"
