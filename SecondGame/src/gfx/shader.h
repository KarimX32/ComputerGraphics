#pragma once
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>
#include <vector>

#include "gfx/gl.h"

// A GLSL program loaded from one file in shaders/. The file holds every stage, separated by
// #ifdef VERTEX / FRAGMENT / COMPUTE blocks; the loader prepends "#version 430 core" and the
// stage define, resolves #include "x.glsl", and adds caller-provided #defines (variants).
class Shader {
public:
    Shader() = default;
    Shader(const std::string& file, std::vector<std::string> defines = {}, bool compute = false);
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    bool reload();  // recompiles; keeps the old program if the new one fails
    void use() const { glUseProgram(prog_); }
    GLuint id() const { return prog_; }
    bool valid() const { return prog_ != 0; }
    const std::string& file() const { return file_; }

    GLint loc(const char* name);
    void set(const char* n, int v) { glUniform1i(loc(n), v); }
    void set(const char* n, float v) { glUniform1f(loc(n), v); }
    void set(const char* n, const glm::vec2& v) { glUniform2f(loc(n), v.x, v.y); }
    void set(const char* n, const glm::vec3& v) { glUniform3f(loc(n), v.x, v.y, v.z); }
    void set(const char* n, const glm::vec4& v) { glUniform4f(loc(n), v.x, v.y, v.z, v.w); }
    void set(const char* n, const glm::mat4& m) { glUniformMatrix4fv(loc(n), 1, GL_FALSE, &m[0][0]); }
    void set(const char* n, const glm::mat3& m) { glUniformMatrix3fv(loc(n), 1, GL_FALSE, &m[0][0]); }
    // Binds texture `tex` of `target` to `unit` and points sampler uniform `n` at it.
    void tex(const char* n, int unit, GLuint tex, GLenum target = GL_TEXTURE_2D);

    // Every live shader registers itself so F5 can hot-reload all of them.
    static void reloadAll();

private:
    std::string file_;
    std::vector<std::string> defines_;
    bool compute_ = false;
    GLuint prog_ = 0;
    std::unordered_map<std::string, GLint> locs_;
};
