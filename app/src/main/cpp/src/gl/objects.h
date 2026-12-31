// Owners of OpenGL objects, which free them on their own.
#pragma once

#include <GLES3/gl3.h>

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "base/pixels.h"
#include "model/mesh.h"

namespace kortavo::gl {

class Program {
public:
    // draw() draws one rectangle: its vertices come from gl_VertexID. A mistake in the source goes to the log, and
    // the program then draws nothing.
    Program(std::string_view vertex, const std::string& fragment);
    ~Program() { glDeleteProgram(id_); }
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    bool valid() const { return valid_; }
    // Makes it the current one; set() goes to the current one.
    const Program& use() const;
    const Program& set(const char* name, float value) const;
    const Program& set(const char* name, float x, float y) const;
    const Program& set(const char* name, float x, float y, float z) const;
    const Program& set(const char* name, float x, float y, float z, float w) const;
    const Program& setInt(const char* name, int value) const;
    const Program& setMatrix(const char* name, const float* numbers) const;  // four by four, column after column
    // A texture in one of the slots.
    const Program& setTexture(const char* name, int slot, GLuint texture, GLenum kind = GL_TEXTURE_2D) const;
    void draw() const;

private:
    GLint at(const char* name) const;

    GLuint id_ = 0;
    bool valid_ = false;
    mutable std::unordered_map<std::string, GLint> places_;
};

class Texture {
public:
    Texture() = default;
    Texture(int width, int height, GLenum format = GL_RGBA8);  // empty, to draw into
    // Smooth when drawn small. Colors are multiplied by their alpha, except as they are in a picture of numbers or of a model.
    enum class Alpha { Multiplied, AsIs };
    explicit Texture(const Pixels& pixels, Alpha alpha = Alpha::Multiplied);
    // One number in each pixel, a byte, which shaders find in red.
    Texture(int width, int height, const uint8_t* bytes);
    // Numbers for texelFetch(), four in each texel, kNumbersWide texels in a row.
    explicit Texture(const std::vector<float>& numbers);
    static constexpr int kNumbersWide = 512;
    // Numbers with a smooth way from one to the next, three for each texel: a table, or with a depth a cube.
    static Texture smooth(const std::vector<float>& numbers, int width, int height);
    static Texture smooth(const std::vector<float>& numbers, int width, int height, int depth);
    ~Texture() { glDeleteTextures(1, &id_); }
    Texture(Texture&& other) noexcept { *this = std::move(other); }
    Texture& operator=(Texture&& other) noexcept {
        std::swap(id_, other.id_);
        std::swap(width, other.width);
        std::swap(height, other.height);
        return *this;
    }

    GLuint id() const { return id_; }
    // Beyond its edges it begins again, instead of going on with the last color.
    void repeat() const;
    int width = 0, height = 0;

private:
    GLuint id_ = 0;
};

// A texture to draw into.
class Target {
public:
    // GL_RGBA16F, to add many pictures up: only where canAddUp().
    Target(int width, int height, GLenum format = GL_RGBA8);
    ~Target() { glDeleteFramebuffers(1, &framebuffer_); }
    Target(const Target&) = delete;
    Target& operator=(const Target&) = delete;

    // What is drawn next goes here.
    void bind() const;
    void clear(float r, float g, float b, float a) const;
    GLuint texture() const { return texture_.id(); }
    GLenum format() const { return format_; }
    GLuint framebuffer() const { return framebuffer_; }
    int width() const { return texture_.width; }
    int height() const { return texture_.height; }

private:
    Texture texture_;
    GLuint framebuffer_ = 0;
    GLenum format_;
};

// Whether this chip draws into GL_RGBA16F, which nearly all do.
bool canAddUp();

// Triangles that stay on the graphics chip.
class Body {
public:
    explicit Body(const model::Mesh& mesh);
    ~Body();
    Body(const Body&) = delete;
    Body& operator=(const Body&) = delete;

    // With its places in slot 0, its normals in 1, where in the picture in 2, and its own color in 3.
    void draw(const model::Part& part) const;

private:
    GLuint vertices_ = 0, buffers_[2] = {};
};

// To draw bodies into: it knows what is before what, and its edges are smooth.
class Room {
public:
    Room(int width, int height);
    ~Room();
    Room(const Room&) = delete;
    Room& operator=(const Room&) = delete;

    // Empties it. What is drawn next goes here, until copyTo().
    void begin() const;
    void copyTo(const Target& target) const;

    const int width, height;

private:
    GLuint framebuffer_ = 0, buffers_[2] = {};
};

// Targets are used for a moment and needed again with the next frame, so they come back here instead of being freed.
class TargetPool {
public:
    struct Return {
        TargetPool* pool = nullptr;
        void operator()(Target* target) const { pool->free_.emplace_back(target); }
    };
    using Lent = std::unique_ptr<Target, Return>;

    // `most`: how many are kept that nobody uses.
    explicit TargetPool(size_t most = 8) : most_(most) {}

    Lent take(int width, int height, GLenum format = GL_RGBA8);
    void clear() { free_.clear(); }

private:
    size_t most_;
    std::vector<std::unique_ptr<Target>> free_;
};

}  // namespace kortavo::gl
