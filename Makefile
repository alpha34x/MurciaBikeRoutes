CXX = cl.exe
CXXFLAGS = /O2 /EHsc /std:c++17 /nologo /I. /Iinclude
OBJ_DIR = obj
TARGET = main.exe

OBJS = $(OBJ_DIR)\main.obj \
       $(OBJ_DIR)\Grafo.obj \
       $(OBJ_DIR)\Algoritmos.obj \
       $(OBJ_DIR)\CargadorOSM.obj \
       $(OBJ_DIR)\ExportadorHTML.obj

all: $(TARGET)

$(OBJ_DIR):
	@if not exist $(OBJ_DIR) mkdir $(OBJ_DIR)

$(TARGET): $(OBJ_DIR) $(OBJS)
	$(CXX) /nologo /Fe:$(TARGET) $(OBJS)

$(OBJ_DIR)\main.obj: main.cpp include\Grafo.h include\CargadorOSM.h include\Algoritmos.h include\ExportadorHTML.h include\Nodo.h include\Arista.h
	$(CXX) /c $(CXXFLAGS) /Fo:$@ main.cpp

$(OBJ_DIR)\Grafo.obj: src\Grafo.cpp include\Grafo.h include\Nodo.h include\Arista.h
	$(CXX) /c $(CXXFLAGS) /Fo:$@ src\Grafo.cpp

$(OBJ_DIR)\Algoritmos.obj: src\Algoritmos.cpp include\Algoritmos.h include\Grafo.h include\Nodo.h include\Arista.h
	$(CXX) /c $(CXXFLAGS) /Fo:$@ src\Algoritmos.cpp

$(OBJ_DIR)\CargadorOSM.obj: src\CargadorOSM.cpp include\CargadorOSM.h include\Grafo.h include\Nodo.h include\Arista.h
	$(CXX) /c $(CXXFLAGS) /Fo:$@ src\CargadorOSM.cpp

$(OBJ_DIR)\ExportadorHTML.obj: src\ExportadorHTML.cpp include\ExportadorHTML.h include\Grafo.h include\Algoritmos.h include\Nodo.h include\Arista.h
	$(CXX) /c $(CXXFLAGS) /Fo:$@ src\ExportadorHTML.cpp

run: $(TARGET)
	.\$(TARGET)

clean:
	@if exist $(OBJ_DIR) rmdir /s /q $(OBJ_DIR)
	@if exist $(TARGET) del /q $(TARGET)