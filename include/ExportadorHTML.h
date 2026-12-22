#ifndef EXPORTADOR_HTML_H
#define EXPORTADOR_HTML_H

#include <string>
#include "Grafo.h"
#include "Algoritmos.h"

class ExportadorHTML {
public:
    static bool exportarRuta(
        const Grafo& grafo,
        const Ruta& ruta,
        const std::string& archivoSalida
    );
};

#endif