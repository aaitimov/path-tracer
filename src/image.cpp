#include "image.h"
#include <cmath>
#include <thread>

Image::Image(unsigned width, unsigned height) : m_width(width), m_height(height)
{
    m_values = new Color[width * height];
}

Image::~Image()
{
    delete[] m_values;
}

const Color &Image::at(unsigned x, unsigned y) const
{
    return m_values[y * m_width + x];
}

void Image::setColor(unsigned x, unsigned y, Color c)
{
    m_values[y * m_width + x] = c;
}

unsigned Image::getWidth() const
{
    return m_width;
}

unsigned Image::getHeight() const
{
    return m_height;
}

void Image::forEach(std::function<void(unsigned, unsigned, const Color &)> callback) const
{
    std::thread t1([&] {
        for (unsigned y = 0; y < m_height / 4; y++)
        {
            for (unsigned x = 0; x < m_width; x++)
            {
                callback(x, y, m_values[y * m_width + x]);
            }
        }
    });
    std::thread t2([&] {
        for (unsigned y = m_height / 4; y < m_height / 2; y++)
        {
            for (unsigned x = 0; x < m_width; x++)
            {
                callback(x, y, m_values[y * m_width + x]);
            }
        }
    });
    std::thread t3([&] {
        for (unsigned y = m_height / 2; y < m_height * 3 / 4; y++)
        {
            for (unsigned x = 0; x < m_width; x++)
            {
                callback(x, y, m_values[y * m_width + x]);
            }
        }
    });
    std::thread t4([&] {
        for (unsigned y = m_height * 3 / 4; y < m_height; y++)
        {
            for (unsigned x = 0; x < m_width; x++)
            {
                callback(x, y, m_values[y * m_width + x]);
            }
        }
    });
    t1.join();
    t2.join();
    t3.join();
    t4.join();
    //Thread Pool init with number of cores in cpu and a task queue. add tasks that execute callback for each pixel
}

inline unsigned char colorComponentToByte(double color, double gamma = 2.2)
{
    return static_cast<unsigned char>(pow(color, 1 / gamma) * 255);
}

void encodeBmp(const Image &image, std::ostream &out)
{
    unsigned width = image.getWidth();
    unsigned height = image.getHeight();

    time_t now = time(0);
    tm *time = localtime(&now);

    int fileSize = 54 + 3 * width * height;

    unsigned char bmpFileHeader[14];
    unsigned char bmpInfoHeader[40];

    bmpFileHeader[0] = static_cast<unsigned char>('B');
    bmpFileHeader[1] = static_cast<unsigned char>('M');
    //Size of file, 4 bytes
    bmpFileHeader[2] = static_cast<unsigned char>(fileSize);
    bmpFileHeader[3] = static_cast<unsigned char>(fileSize >> 8);
    bmpFileHeader[4] = static_cast<unsigned char>(fileSize >> 16);
    bmpFileHeader[5] = static_cast<unsigned char>(fileSize >> 24);
    //Reserved, 2 bytes
    bmpFileHeader[6] = 0;
    bmpFileHeader[7] = 0;
    //Reserved, 2 bytes
    bmpFileHeader[8] = 0;
    bmpFileHeader[9] = 0;
    //Offset, 4 bytes
    bmpFileHeader[10] = 54;
    bmpFileHeader[11] = 0;
    bmpFileHeader[12] = 0;
    bmpFileHeader[13] = 0;

    //Size of information header, 4 bytes
    bmpInfoHeader[0] = 40;
    bmpInfoHeader[1] = 0;
    bmpInfoHeader[2] = 0;
    bmpInfoHeader[3] = 0;
    //Image width, 4 bytes
    bmpInfoHeader[4] = static_cast<unsigned char>(width);
    bmpInfoHeader[5] = static_cast<unsigned char>(width >> 8);
    bmpInfoHeader[6] = static_cast<unsigned char>(width >> 16);
    bmpInfoHeader[7] = static_cast<unsigned char>(width >> 24);
    //Image height, 4 bytes
    bmpInfoHeader[8] = static_cast<unsigned char>(height);
    bmpInfoHeader[9] = static_cast<unsigned char>(height >> 8);
    bmpInfoHeader[10] = static_cast<unsigned char>(height >> 16);
    bmpInfoHeader[11] = static_cast<unsigned char>(height >> 24);
    //Number of colour planes, 2 bytes
    bmpInfoHeader[12] = 1;
    bmpInfoHeader[13] = 0;
    //Number of bits per pixel, 2 bytes
    bmpInfoHeader[14] = 24;
    bmpInfoHeader[15] = 0;

    for (int i = 16; i < 40; i++)
    {
        bmpInfoHeader[i] = 0;
    }

    out.write((char *)bmpFileHeader, 14);
    out.write((char *)bmpInfoHeader, 40);

    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            Color c = image.at(x, y);
            c.clamp();
            unsigned char bgr[3] = {colorComponentToByte(c.b), colorComponentToByte(c.g), colorComponentToByte(c.r)};
            out.write((char *)bgr, 3);
        }
    }
}