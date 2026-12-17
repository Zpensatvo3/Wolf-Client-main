#define NOMINMAX
#include "../src/gui/menu_blur.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

int main()
{
    WNDCLASSW window_class{};
    window_class.style = CS_OWNDC;
    window_class.lpfnWndProc = DefWindowProcW;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = L"OneStepBlurFixture";
    assert(RegisterClassW(&window_class));
    const HWND window = CreateWindowW(window_class.lpszClassName, L"", WS_POPUP,
        0, 0, 128, 128, nullptr, nullptr, window_class.hInstance, nullptr);
    assert(window);
    const HDC device = GetDC(window);
    PIXELFORMATDESCRIPTOR format{};
    format.nSize = sizeof(format);
    format.nVersion = 1;
    format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    format.iPixelType = PFD_TYPE_RGBA;
    format.cColorBits = 24;
    const int pixel_format = ChoosePixelFormat(device, &format);
    assert(pixel_format && SetPixelFormat(device, pixel_format, &format));
    const HGLRC context = wglCreateContext(device);
    assert(context && wglMakeCurrent(device, context));
    glDrawBuffer(GL_BACK);
    glReadBuffer(GL_BACK);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glClearColor(1, 1, 1, 1);
    for (int y = 0; y < 128; y += 4)
        for (int x = 0; x < 128; x += 4)
            if ((x + y) % 8 == 0) {
                glScissor(x, y, 4, 4);
                glClear(GL_COLOR_BUFFER_BIT);
            }
    glScissor(1, 1, 1, 1);
    gui::menu_blur blur;
    const GLuint texture = blur.capture(128, 128);
    if (!texture) {
        std::puts("SKIP: framebuffer blits unavailable on this GL context");
    } else {
        assert(glIsEnabled(GL_SCISSOR_TEST));
        GLint draw = 1, read = 1, binding = 1;
        glGetIntegerv(0x8CA6, &draw);
        glGetIntegerv(0x8CAA, &read);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &binding);
        assert(draw == 0 && read == 0 && binding == 0);
        glBindTexture(GL_TEXTURE_2D, texture);
        std::vector<GLubyte> pixels(8 * 8 * 4);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        for (std::size_t i = 0; i < pixels.size(); i += 4)
            assert(pixels[i] >= 120 && pixels[i] <= 136 && pixels[i+3] == 255);
        assert(glGetError() == GL_NO_ERROR);
        std::puts("PASS: live framebuffer blur, opaque output, GL state restoration");
    }
    blur.reset();
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(context);
    ReleaseDC(window, device);
    DestroyWindow(window);
}
