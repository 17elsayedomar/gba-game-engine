// The single place where stb_image's implementation is compiled.
// Only the PNG decoder is included, and stb never opens files itself (we pass it
// bytes), so file names with non-ASCII characters work on Windows.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"
