#include "shader.h"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace {

std::vector<std::string>& searchPaths() {
    static std::vector<std::string> paths;
    return paths;
}

// Resolves `#include "name"` recursively so the PBR/tonemap helpers can live in
// one place. Keeps a depth cap instead of tracking cycles precisely.
bool loadWithIncludes(const std::string& name, std::string& out, int depth) {
    if (depth > 8) {
        std::fprintf(stderr, "[shader] #include nested too deeply at '%s'\n", name.c_str());
        return false;
    }
    std::string src, path;
    if (!shaders::readFile(name, src, path)) {
        std::fprintf(stderr, "[shader] cannot open '%s'\n", name.c_str());
        return false;
    }

    std::istringstream in(src);
    std::string line;
    std::ostringstream result;
    while (std::getline(in, line)) {
        const std::size_t hash = line.find("#include");
        if (hash != std::string::npos && line.find_first_not_of(" \t") == hash) {
            const std::size_t a = line.find('"', hash);
            const std::size_t b = (a == std::string::npos) ? a : line.find('"', a + 1);
            if (a != std::string::npos && b != std::string::npos) {
                std::string included;
                if (!loadWithIncludes(line.substr(a + 1, b - a - 1), included, depth + 1)) return false;
                result << included << '\n';
                continue;
            }
        }
        result << line << '\n';
    }
    out = result.str();
    return true;
}

GLuint compileStage(GLenum type, const std::string& source, const std::string& label) {
    GLuint sh = glCreateShader(type);
    const char* ptr = source.c_str();
    const GLint len = static_cast<GLint>(source.size());
    glShaderSource(sh, 1, &ptr, &len);
    glCompileShader(sh);

    GLint ok = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint logLen = 0;
        glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &logLen);
        std::string log(static_cast<std::size_t>(logLen > 1 ? logLen : 1), '\0');
        glGetShaderInfoLog(sh, logLen, nullptr, log.data());
        std::fprintf(stderr, "[shader] %s failed to compile:\n%s\n", label.c_str(), log.c_str());
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

}  // namespace

namespace shaders {

void addSearchPath(const std::string& dir) { searchPaths().push_back(dir); }

bool readFile(const std::string& name, std::string& out, std::string& resolvedPath) {
    for (const std::string& dir : searchPaths()) {
        std::string full = dir.empty() ? name : dir + "/" + name;
        std::ifstream f(full, std::ios::binary);
        if (!f) continue;
        std::ostringstream ss;
        ss << f.rdbuf();
        out = ss.str();
        resolvedPath = full;
        return true;
    }
    return false;
}

}  // namespace shaders

Shader::~Shader() {
    if (program_) glDeleteProgram(program_);
}

bool Shader::loadGraphics(const std::string& vertexFile, const std::string& fragmentFile,
                          const std::string& geometryFile) {
    vertexFile_ = vertexFile;
    fragmentFile_ = fragmentFile;
    geometryFile_ = geometryFile;
    computeFile_.clear();
    return build();
}

bool Shader::loadCompute(const std::string& computeFile) {
    computeFile_ = computeFile;
    vertexFile_.clear();
    fragmentFile_.clear();
    geometryFile_.clear();
    return build();
}

bool Shader::reload() { return build(); }

bool Shader::build() {
    std::vector<GLuint> stages;
    auto addStage = [&](GLenum type, const std::string& file) -> bool {
        if (file.empty()) return true;
        std::string src;
        if (!loadWithIncludes(file, src, 0)) return false;
        GLuint sh = compileStage(type, src, file);
        if (!sh) return false;
        stages.push_back(sh);
        return true;
    };

    bool ok = addStage(GL_VERTEX_SHADER, vertexFile_) &&
              addStage(GL_GEOMETRY_SHADER, geometryFile_) &&
              addStage(GL_FRAGMENT_SHADER, fragmentFile_) &&
              addStage(GL_COMPUTE_SHADER, computeFile_);

    GLuint prog = 0;
    if (ok) {
        prog = glCreateProgram();
        for (GLuint s : stages) glAttachShader(prog, s);
        glLinkProgram(prog);
        GLint linked = GL_FALSE;
        glGetProgramiv(prog, GL_LINK_STATUS, &linked);
        if (!linked) {
            GLint logLen = 0;
            glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &logLen);
            std::string log(static_cast<std::size_t>(logLen > 1 ? logLen : 1), '\0');
            glGetProgramInfoLog(prog, logLen, nullptr, log.data());
            std::fprintf(stderr, "[shader] link failed (%s / %s / %s):\n%s\n", vertexFile_.c_str(),
                         fragmentFile_.c_str(), computeFile_.c_str(), log.c_str());
            glDeleteProgram(prog);
            prog = 0;
            ok = false;
        }
    }
    for (GLuint s : stages) glDeleteShader(s);

    if (!ok) return false;  // keep whatever program we already had

    if (program_) glDeleteProgram(program_);
    program_ = prog;
    uniforms_.clear();
    return true;
}

GLint Shader::location(const char* name) {
    auto it = uniforms_.find(name);
    if (it != uniforms_.end()) return it->second;
    GLint loc = glGetUniformLocation(program_, name);
    uniforms_.emplace(name, loc);
    return loc;
}

void Shader::set(const char* name, int v) { glUniform1i(location(name), v); }
void Shader::set(const char* name, float v) { glUniform1f(location(name), v); }
void Shader::set(const char* name, float a, float b) { glUniform2f(location(name), a, b); }
void Shader::set(const char* name, const m3::Vec3& v) { glUniform3f(location(name), v.x, v.y, v.z); }
void Shader::set(const char* name, const m3::Mat4& v) {
    glUniformMatrix4fv(location(name), 1, GL_FALSE, v.m);
}
