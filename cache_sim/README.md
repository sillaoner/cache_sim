# Cache Simulator – README

## 1. Project Description
This project is a C++17-based cache simulator that processes memory access traces and reports cache performance metrics including hit rate, miss rate, miss types, and AMAT. No external libraries are used.

## 2. Files Included
- `cache_sim.cpp` – Main source code  
- `report.pdf` – Project report  
- `README.md` – This file  

## 3. How to Compile and Run
### Using Visual Studio  
1. Open the solution folder.  
2. Build: **Ctrl + Shift + B**  
3. Ensure the executable directory contains `config.txt` and the trace file.  
4. Run with **Local Windows Debugger**.

### Using Terminal  
```
g++ -std=c++17 cache_sim.cpp -o cache_sim
./cache_sim
```

## 4. Input/Output Format
- Input: Memory access trace file  
- Output:  
  - Total loads/stores  
  - Hit/miss counts  
  - Miss types (compulsory, conflict, capacity)  
  - Hit rate  
  - AMAT  

## 5. Requirements
- C++17  
- No external libraries  
- Standard I/O only  

