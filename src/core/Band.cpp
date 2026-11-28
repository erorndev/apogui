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
  }
  return "PK";
}

bool HasGain(Band::Type type) {
  return type != Band::Type::LowPass && type != Band::Type::HighPass;
}

}
