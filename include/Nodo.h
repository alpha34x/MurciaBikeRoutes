
#ifndef NODO_H
#define NODO_H

#include <string>

struct Nodo {
    long long idOSM;
    std::string nombre;
    double latitud;
    double longitud;
    double altitud;

    // Indica si la altitud procede de un dato válido del MDT.
    bool altitudConocida = false;
};

#endif
