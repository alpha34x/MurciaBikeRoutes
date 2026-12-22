
#ifndef CARGADOR_OSM_H
#define CARGADOR_OSM_H

#include <string>
#include "Grafo.h"

class CargadorOSM {
public:
    static bool cargarVertices(
        const std::string& archivoAltitudes,
        const std::string& archivoVertices,
        Grafo& grafo
    );

    static bool cargarAristas(
        const std::string& archivoAltitudes,
        const std::string& archivoVias,
        Grafo& grafo
    );
};

#endif
