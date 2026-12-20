// GLSL program wrapper: loads from disk (so F5 can hot-reload), resolves a
// simple #include directive, and caches uniform locations.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "gl46.h"
#include "math3d.h"

namespace shaders {
// Directories searched for shader files, in order. Set once at startup.
void addSearchPath(const std::string& dir);
bool readFile(const std::string& name, std::string& out, std::string& resolvedPath);
}  // namespace shaders

class Shader {
public:
    Shader() = default;
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Graphics program. `geometryFile` may be empty.
    bool loadGraphics(const std::string& vertexFile, const std::string& fragmentFile,
                      const std::string& geometryFile = {});
    bool loadCompute(const std::string& computeFile);
    // Recompiles from the same files; keeps the old program if compilation fails.
    bool reload();

    void use() const { glUseProgram(program_); }
    GLuint id() const { return program_; }
    bool valid() const { return program_ != 0; }

    void set(const char* name, int v);
    void set(const char* name, float v);
    void set(const char* name, float a, float b);
    void set(const char* name, const m3::Vec3& v);
    void set(const char* name, const m3::Mat4& v);

private:
    GLint location(const char* name);
    bool build();

    GLuint program_ = 0;
    std::string vertexFile_, fragmentFile_, geometryFile_, computeFile_;
    std::unordered_map<std::string, GLint> uniforms_;
};
