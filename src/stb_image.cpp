// The implementation of stb_image (Sean Barrett, public domain), the image reader behind
// Texture::load. Its own file, so that its code is compiled once and not linted.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG // readable reasons, such as "unknown image type"
#define STBI_WINDOWS_UTF8	 // paths are UTF-8 on Windows too
#include <stb_image.h>
