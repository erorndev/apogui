#pragma once

#include "ui/Theme.h"

#include <windows.h>

#include <cstdint>

namespace apo
{

  COLORREF ToColorRef(uint32_t rgb);
  COLORREF Blend(Color over, Color under, float alpha);
  COLORREF Blend(Color over, Color under);

  void FillSolid(HDC dc, const RECT &rect, COLORREF color);
  void FillRoundRect(HDC dc, const RECT &rect, float radius, COLORREF color);

  HFONT CreateUiFont(int pixelHeight);
  HFONT CreateFaceFont(const wchar_t *face, int pixelHeight);

  bool SelectAllInEdit(const MSG &msg);

  class OffscreenDc
  {
  public:
    OffscreenDc(HDC target, const RECT &client);
    ~OffscreenDc();
    OffscreenDc(const OffscreenDc &) = delete;
    OffscreenDc &operator=(const OffscreenDc &) = delete;

    HDC Get() const { return dc_; }

  private:
    HDC target_;
    RECT client_;
    HDC dc_;
    HBITMAP bitmap_;
    HGDIOBJ old_;
  };

}
