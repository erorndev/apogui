#include "core/Presets.h"

#include <algorithm>
#include <cwctype>
#include <system_error>

namespace apo
{
  namespace
  {

    constexpr size_t kMaxNameLength = 64;
    constexpr wchar_t kExtension[] = L".yaml";

    bool SameName(std::wstring_view a, std::wstring_view b)
    {
      return std::ranges::equal(a, b, [](wchar_t x, wchar_t y) {
        return std::towlower(x) == std::towlower(y);
      });
    }

  }

  bool IsValidPresetName(std::wstring_view name)
  {
    if (name.empty() || name.size() > kMaxNameLength)
      return false;
    if (name.front() == L' ' || name.back() == L' ' || name.back() == L'.')
      return false;
    for (wchar_t c : name) {
      if (c < 0x20 ||
          std::wstring_view(L"\\/:*?\"<>|").find(c) != std::wstring_view::npos)
        return false;
    }
    std::wstring_view stem = name.substr(0, name.find(L'.'));
    for (std::wstring_view reserved : {L"CON", L"PRN", L"AUX", L"NUL"}) {
      if (SameName(stem, reserved))
        return false;
    }
    if (stem.size() == 4 && stem[3] >= L'0' && stem[3] <= L'9' &&
        (SameName(stem.substr(0, 3), L"COM") ||
         SameName(stem.substr(0, 3), L"LPT")))
      return false;
    return true;
  }

  std::filesystem::path PresetPath(const std::filesystem::path &folder,
                                   std::wstring_view name)
  {
    return folder / (std::wstring(name) + kExtension);
  }

  std::vector<std::wstring> ListPresets(const std::filesystem::path &folder)
  {
    std::vector<std::wstring> names;
    std::error_code ec;
    for (const auto &entry : std::filesystem::directory_iterator(folder, ec)) {
      if (entry.is_regular_file() && entry.path().extension() == kExtension)
        names.push_back(entry.path().stem().wstring());
    }
    std::ranges::sort(names, [](const std::wstring &a, const std::wstring &b) {
      return std::lexicographical_compare(
          a.begin(), a.end(), b.begin(), b.end(), [](wchar_t x, wchar_t y) {
            return std::towlower(x) < std::towlower(y);
          });
    });
    return names;
  }

  std::optional<Profile> LoadPreset(const std::filesystem::path &folder,
                                    std::wstring_view name)
  {
    if (!IsValidPresetName(name))
      return std::nullopt;
    return LoadProfile(PresetPath(folder, name));
  }

  bool SavePreset(const std::filesystem::path &folder, std::wstring_view name,
                  const Profile &profile)
  {
    if (!IsValidPresetName(name))
      return false;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    return SaveProfile(PresetPath(folder, name), EqualizerOnly(profile));
  }

  bool RenamePreset(const std::filesystem::path &folder, std::wstring_view from,
                    std::wstring_view to)
  {
    if (!IsValidPresetName(from) || !IsValidPresetName(to))
      return false;
    std::error_code ec;
    if (!SameName(from, to) &&
        std::filesystem::exists(PresetPath(folder, to), ec))
      return false;
    std::filesystem::rename(PresetPath(folder, from), PresetPath(folder, to),
                            ec);
    return !ec;
  }

  bool DeletePreset(const std::filesystem::path &folder, std::wstring_view name)
  {
    if (!IsValidPresetName(name))
      return false;
    std::error_code ec;
    return std::filesystem::remove(PresetPath(folder, name), ec);
  }

}
