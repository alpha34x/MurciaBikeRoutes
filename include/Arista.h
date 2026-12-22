#ifndef ARISTA_H
#define ARISTA_H

#include <vector>

enum class TipoSuperficie {
    ASFALTO = 0,
    GRAVEL_PISTA = 1,
    SENDA_MTB = 2,
    DESCONOCIDA = 3
};

enum class CalidadAltimetrica {
    COMPLETA = 0,
    PARCIAL = 1,
    SIN_ALTITUD = 2
};

enum class TipoVia {
    CYCLEWAY = 0,
    TERCIARIA_RURAL = 1,
    SECUNDARIA = 2,
    PISTA_SENDA = 3,
    URBANA = 4,
    PRIMARIA = 5,
    TRUNK = 6,
    OTRA = 7
};

struct PuntoGeografico {
    long long idOSM = 0;
    double latitud = 0.0;
    double longitud = 0.0;
    double altitud = 0.0;
    bool altitudConocida = false;
};

struct Arista {
    int id = -1;
    int idTramo = -1;
    int destino = -1;
    double distancia = 0.0;
    double desnivel = 0.0;
    TipoSuperficie superficie = TipoSuperficie::DESCONOCIDA;
    bool superficieExplicita = false;
    CalidadAltimetrica calidadAltimetrica = CalidadAltimetrica::COMPLETA;
    TipoVia tipoVia = TipoVia::OTRA;
    bool viaCiclista = false;
    std::vector<PuntoGeografico> geometria;
};

#endif