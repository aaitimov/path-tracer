#pragma once
#include <iostream>
#include <functional>
#include "color.h"

class Image
{
private:
  unsigned m_width, m_height;
  Color *m_values;

public:
  Image(unsigned width, unsigned height);
  
  ~Image();

  const Color &at(unsigned x, unsigned y) const;

  void setColor(unsigned x, unsigned y, Color c);

  unsigned getWidth() const;

  unsigned getHeight() const;

  void forEach(std::function<void(unsigned, unsigned, const Color &)> callback) const;
};

void encodeBmp(const Image &image, std::ostream &out);