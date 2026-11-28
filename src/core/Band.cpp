#include "core/Band.h"

namespace apo {

std::string_view TypeCode(Band::Type type) {
  switch (type) {
  case Band::Type::Peaking:
    return "PK";
  case Band::Type::LowShelf:
    return "LSC";
  case Band::Type::HighShelf:
    return "HSC";
  case Band::Type::LowPass:
    return "LPQ";
  case Band::Type::HighPass:
    return "HPQ";
  case Band::Type::Notch:
    return "NO";
  case Band::Type::BandPass:
    return "BP";
  case Band::Type::AllPass:
    return "AP";
  }
  return "PK";
}

bool HasGain(Band::Type type) {
  return type == Band::Type::Peaking || type == Band::Type::LowShelf ||
         type == Band::Type::HighShelf;
}

}
