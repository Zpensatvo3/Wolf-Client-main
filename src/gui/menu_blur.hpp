#pragma once

#include <windows.h>
#include <gl/GL.h>
#include <array>
#include <algorithm>
#include <cstdint>

namespace gui
{
    // Owned by the UI GL context. Only GPU copies; no readback or game framebuffer writes.
    class menu_blur
    {
        using generate_fn = void (APIENTRY*)(GLsizei, GLuint*);
        using delete_fn = void (APIENTRY*)(GLsizei, const GLuint*);
        using bind_fn = void (APIENTRY*)(GLenum, GLuint);
        using attach_fn = void (APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint);
        using status_fn = GLenum (APIENTRY*)(GLenum);
        using blit_fn = void (APIENTRY*)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
        static constexpr GLenum framebuffer = 0x8D40, read_buffer = 0x8CA8, draw_buffer = 0x8CA9;
        static constexpr GLenum color_attachment = 0x8CE0, framebuffer_complete = 0x8CD5;
        static constexpr GLenum read_binding = 0x8CAA, draw_binding = 0x8CA6, clamp_to_edge = 0x812F;
        static constexpr int levels = 5;
        static constexpr int output_level = 2;
        generate_fn generate_ = nullptr;
        delete_fn remove_ = nullptr;
        bind_fn bind_ = nullptr;
        attach_fn attach_ = nullptr;
        status_fn status_ = nullptr;
        blit_fn blit_ = nullptr;
        std::array<GLuint, levels> surfaces_{}, textures_{};
        int width_ = 0, height_ = 0;
        bool multisampled_ = false;
        bool loaded_ = false, ready_ = false;

        template<class Fn> static Fn load(const char* name)
        {
            const auto address = wglGetProcAddress(name);
            const auto value = reinterpret_cast<std::intptr_t>(address);
            return value <= 3 ? nullptr : reinterpret_cast<Fn>(address);
        }

    public:
        void reset()
        {
            if (remove_) remove_(levels, surfaces_.data());
            glDeleteTextures(levels, textures_.data());
            *this = {};
        }

        GLuint capture(int width, int height)
        {
            if (width < 16 || height < 16) return 0;
            if (!loaded_) {
                loaded_ = true;
                generate_ = load<generate_fn>("glGenFramebuffers");
                remove_ = load<delete_fn>("glDeleteFramebuffers");
                bind_ = load<bind_fn>("glBindFramebuffer");
                attach_ = load<attach_fn>("glFramebufferTexture2D");
                status_ = load<status_fn>("glCheckFramebufferStatus");
                blit_ = load<blit_fn>("glBlitFramebuffer");
            }
            if (!generate_ || !remove_ || !bind_ || !attach_ || !status_ || !blit_) return 0;
            GLint old_read = 0, old_draw = 0;
            glGetIntegerv(read_binding, &old_read);
            glGetIntegerv(draw_binding, &old_draw);
            if (width != width_ || height != height_) {
                width_ = width;
                height_ = height;
                GLint old_texture = 0, max_texture = 0;
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_texture);
                glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture);
                ready_ = width <= max_texture && height <= max_texture;
                if (ready_) {
                    // Only multisampled windows need a full-size resolve before downsampling.
                    bind_(draw_buffer, 0);
                    GLint sample_buffers = 0;
                    glGetIntegerv(0x80A8 /* GL_SAMPLE_BUFFERS */, &sample_buffers);
                    multisampled_ = sample_buffers > 0;
                    if (!surfaces_[0]) generate_(levels, surfaces_.data());
                    if (!textures_[0]) glGenTextures(levels, textures_.data());
                    for (int i = multisampled_ ? 0 : 1; i < levels && ready_; ++i) {
                        if (!surfaces_[i] || !textures_[i]) { ready_ = false; break; }
                        glBindTexture(GL_TEXTURE_2D, textures_[i]);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp_to_edge);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp_to_edge);
                        // The resolved back buffer can contain arbitrary alpha.
                        // Subsequent RGB targets make the final ImGui sample opaque.
                        glTexImage2D(GL_TEXTURE_2D, 0, i == 0 ? GL_RGBA8 : GL_RGB8,
                            width >> i, height >> i, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                        bind_(framebuffer, surfaces_[i]);
                        attach_(framebuffer, color_attachment, GL_TEXTURE_2D, textures_[i], 0);
                        glDrawBuffer(color_attachment);
                        glReadBuffer(color_attachment);
                        ready_ = status_(framebuffer) == framebuffer_complete;
                    }
                }
                glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(old_texture));
            }
            if (ready_) {
                const bool scissor = glIsEnabled(GL_SCISSOR_TEST) != 0;
                if (scissor) glDisable(GL_SCISSOR_TEST);
                bind_(read_buffer, 0);
                if (multisampled_) {
                    bind_(draw_buffer, surfaces_[0]);
                    blit_(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                    bind_(read_buffer, surfaces_[0]);
                }
                // The first source is the back buffer or the full-resolution MSAA resolve.
                auto resample = [&](int from, int to) {
                    if (from != 0) bind_(read_buffer, surfaces_[from]);
                    bind_(draw_buffer, surfaces_[to]);
                    blit_(0, 0, width >> from, height >> from, 0, 0, width >> to, height >> to,
                        GL_COLOR_BUFFER_BIT, GL_LINEAR);
                };
                for (int i = 1; i < levels; ++i) resample(i - 1, i);

                // A bilinear round trip mixes adjacent low-resolution texels on both axes.
                // Reconstruct in stages to soften grid edges without a full-size target.
                constexpr int coarse = levels - 1;
                resample(coarse, coarse - 1);
                resample(coarse - 1, coarse);
                for (int i = coarse; i > output_level; --i) resample(i, i - 1);
                if (scissor) glEnable(GL_SCISSOR_TEST);
            }
            bind_(read_buffer, static_cast<GLuint>(old_read));
            bind_(draw_buffer, static_cast<GLuint>(old_draw));
            return ready_ ? textures_[output_level] : 0;
        }
    };
}
