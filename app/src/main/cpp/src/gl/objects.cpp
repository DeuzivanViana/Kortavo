#include "gl/objects.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>

#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace kortavo::gl {
namespace {

constexpr GLint kSamples = 4;  // of each pixel of a Room

void logError(const char* text) {
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_ERROR, "kortavo", "%s", text);
#else
    std::fprintf(stderr, "%s\n", text);
#endif
}

GLuint compile(GLenum kind, std::string_view source) {
    const GLuint shader = glCreateShader(kind);
    const char* text = source.data();
    const auto length = static_cast<GLint>(source.size());
    glShaderSource(shader, 1, &text, &length);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_FALSE) {
        char message[2048] = "";
        glGetShaderInfoLog(shader, sizeof message, nullptr, message);
        logError(message);
    }
    return shader;
}

}  // namespace

Program::Program(std::string_view vertex, const std::string& fragment) : id_(glCreateProgram()) {
    const GLuint shaders[] = {compile(GL_VERTEX_SHADER, vertex), compile(GL_FRAGMENT_SHADER, fragment)};
    for (const GLuint shader : shaders) glAttachShader(id_, shader);
    glLinkProgram(id_);
    for (const GLuint shader : shaders) glDeleteShader(shader);
    GLint linked = GL_FALSE;
    glGetProgramiv(id_, GL_LINK_STATUS, &linked);
    valid_ = linked == GL_TRUE;
}

GLint Program::at(const char* name) const {
    const auto [place, isNew] = places_.try_emplace(name, -1);
    if (isNew) place->second = glGetUniformLocation(id_, name);
    return place->second;
}

const Program& Program::use() const {
    glUseProgram(valid_ ? id_ : 0);
    return *this;
}

const Program& Program::set(const char* name, float value) const { return glUniform1f(at(name), value), *this; }
const Program& Program::set(const char* name, float x, float y) const { return glUniform2f(at(name), x, y), *this; }
const Program& Program::set(const char* name, float x, float y, float z) const { return glUniform3f(at(name), x, y, z), *this; }
const Program& Program::set(const char* name, float x, float y, float z, float w) const { return glUniform4f(at(name), x, y, z, w), *this; }
const Program& Program::setInt(const char* name, int value) const { return glUniform1i(at(name), value), *this; }

const Program& Program::setMatrix(const char* name, const float* numbers) const { return glUniformMatrix4fv(at(name), 1, GL_FALSE, numbers), *this; }

const Program& Program::setTexture(const char* name, int slot, GLuint texture, GLenum kind) const {
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(slot));
    glBindTexture(kind, texture);
    return setInt(name, slot);
}

void Program::draw() const {
    if (valid_) glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

Texture::Texture(int w, int h, GLenum format) : width(w), height(h) {
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexStorage2D(GL_TEXTURE_2D, 1, format, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

Texture::Texture(const Pixels& pixels, Alpha kind) : width(pixels.width), height(pixels.height) {
    std::vector<uint8_t> premultiplied;
    if (kind == Alpha::Multiplied) premultiplied = pixels.rgba;
    for (size_t i = 0; i < premultiplied.size(); i += 4) {
        const unsigned alpha = premultiplied[i + 3];
        if (alpha == 255) continue;
        for (size_t c = 0; c < 3; c++) premultiplied[i + c] = static_cast<uint8_t>((premultiplied[i + c] * alpha + 127) / 255);
    }
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, kind == Alpha::Multiplied ? premultiplied.data() : pixels.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

Texture::Texture(int w, int h, const uint8_t* bytes) : width(w), height(h) {
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, bytes);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

Texture::Texture(const std::vector<float>& numbers) : width(kNumbersWide) {
    const size_t row = static_cast<size_t>(kNumbersWide) * 4;
    height = static_cast<int>(std::max<size_t>((numbers.size() + row - 1) / row, 1));
    std::vector<float> whole = numbers;
    whole.resize(row * static_cast<size_t>(height));
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, whole.data());
    // Nothing between two numbers means anything.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

namespace {

GLuint smoothTexture(GLenum kind) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(kind, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (const GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(kind, filter, GL_LINEAR);
    for (const GLenum way : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(kind, way, GL_CLAMP_TO_EDGE);
    return id;
}

}  // namespace

// Of numbers with 32 bits, few phones make a smooth way. 16 are enough for colors.
Texture Texture::smooth(const std::vector<float>& numbers, int width, int height) {
    Texture texture;
    texture.id_ = smoothTexture(GL_TEXTURE_2D);
    texture.width = width;
    texture.height = height;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, width, height, 0, GL_RGB, GL_FLOAT, numbers.data());
    return texture;
}

Texture Texture::smooth(const std::vector<float>& numbers, int width, int height, int depth) {
    Texture texture;
    texture.id_ = smoothTexture(GL_TEXTURE_3D);
    texture.width = width;
    texture.height = height;
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGB16F, width, height, depth, 0, GL_RGB, GL_FLOAT, numbers.data());
    return texture;
}

void Texture::repeat() const {
    if (id_ == 0) return;
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}

Target::Target(int width, int height, GLenum format) : texture_(width, height, format), format_(format) {
    glGenFramebuffers(1, &framebuffer_);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_.id(), 0);
}

bool canAddUp() {
    const Target target(4, 4, GL_RGBA16F);
    const bool can = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return can;
}

void Target::bind() const {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glViewport(0, 0, width(), height());
}

void Target::clear(float r, float g, float b, float a) const {
    bind();
    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT);
}

Body::Body(const model::Mesh& mesh) {
    glGenVertexArrays(1, &vertices_);
    glBindVertexArray(vertices_);
    glGenBuffers(2, buffers_);
    glBindBuffer(GL_ARRAY_BUFFER, buffers_[0]);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(model::Vertex)), mesh.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers_[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.corners.size() * sizeof(uint32_t)), mesh.corners.data(), GL_STATIC_DRAW);
    const auto take = [](GLuint slot, GLint numbers, size_t from) {
        glEnableVertexAttribArray(slot);
        glVertexAttribPointer(slot, numbers, GL_FLOAT, GL_FALSE, sizeof(model::Vertex), reinterpret_cast<const void*>(from));
    };
    take(0, 3, offsetof(model::Vertex, place));
    take(1, 3, offsetof(model::Vertex, normal));
    take(2, 2, offsetof(model::Vertex, u));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(model::Vertex), reinterpret_cast<const void*>(offsetof(model::Vertex, tint)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

Body::~Body() {
    glDeleteVertexArrays(1, &vertices_);
    glDeleteBuffers(2, buffers_);
}

void Body::draw(const model::Part& part) const {
    glBindVertexArray(vertices_);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(part.count), GL_UNSIGNED_INT, reinterpret_cast<const void*>(static_cast<size_t>(part.first) * sizeof(uint32_t)));
}

Room::Room(int w, int h) : width(w), height(h) {
    GLint most = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &most);
    const GLsizei samples = std::min(most, kSamples);
    glGenFramebuffers(1, &framebuffer_);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glGenRenderbuffers(2, buffers_);
    glBindRenderbuffer(GL_RENDERBUFFER, buffers_[0]);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffers_[0]);
    glBindRenderbuffer(GL_RENDERBUFFER, buffers_[1]);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, buffers_[1]);
}

Room::~Room() {
    glDeleteFramebuffers(1, &framebuffer_);
    glDeleteRenderbuffers(2, buffers_);
}

void Room::begin() const {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glClearColor(0, 0, 0, 0);
    glClearDepthf(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Room::copyTo(const Target& target) const {
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target.framebuffer());
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    // Phones then need not keep it.
    constexpr GLenum kParts[] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, kParts);
}

TargetPool::Lent TargetPool::take(int width, int height, GLenum format) {
    const auto fits = [&](const auto& target) { return target->width() == width && target->height() == height && target->format() == format; };
    const auto found = std::find_if(free_.begin(), free_.end(), fits);
    if (found == free_.end()) {
        // Sizes of a canvas that is no longer used pile up otherwise.
        if (free_.size() >= most_) free_.erase(free_.begin());
        return Lent(new Target(width, height, format), Return{this});
    }
    Lent target(found->release(), Return{this});
    free_.erase(found);
    return target;
}

}  // namespace kortavo::gl
