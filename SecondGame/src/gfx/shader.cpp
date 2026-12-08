#include "gfx/shader.h"

#include <algorithm>
#include <set>

#include "core/log.h"
#include "core/paths.h"

static std::set<Shader*>& registry() {
    static std::set<Shader*> r;
    return r;
}

// Expands #include "file" recursively (each file once).
static std::string preprocess(const std::string& file, std::set<std::string>& seen, bool& ok) {
    if (seen.count(file)) return {};
    seen.insert(file);
    bool readOk = false;
    std::string src = paths::readText(paths::shader(file), &readOk);
    if (!readOk) {
        logError("Shader file not found: %s", paths::shader(file).c_str());
        ok = false;
        return {};
    }
    std::string out;
    size_t pos = 0;
    while (pos < src.size()) {
        size_t eol = src.find('\n', pos);
        if (eol == std::string::npos) eol = src.size();
        std::string line = src.substr(pos, eol - pos);
        size_t inc = line.find("#include");
        if (inc != std::string::npos && line.find_first_not_of(" \t") == inc) {
            size_t a = line.find('"'), b = line.rfind('"');
            if (a != std::string::npos && b > a) {
                out += preprocess(line.substr(a + 1, b - a - 1), seen, ok);
                out += "\n";
            }
        } else {
            out += line;
            out += "\n";
        }
        pos = eol + 1;
    }
    return out;
}

static GLuint compileStage(GLenum type, const std::string& src, const std::string& name) {
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint okv = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &okv);
    if (!okv) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::string logv(std::max(len, 1), '\0');
        glGetShaderInfoLog(s, len, nullptr, logv.data());
        const char* stage = type == GL_VERTEX_SHADER ? "vertex" : type == GL_FRAGMENT_SHADER ? "fragment" : "compute";
        logError("Shader %s (%s) failed to compile:\n%s", name.c_str(), stage, logv.c_str());
        glDeleteShader(s);
        return 0;
    }
    return s;
}

Shader::Shader(const std::string& file, std::vector<std::string> defines, bool compute)
    : file_(file), defines_(std::move(defines)), compute_(compute) {
    registry().insert(this);
    reload();
}

Shader::~Shader() {
    registry().erase(this);
    if (prog_) glDeleteProgram(prog_);
}

bool Shader::reload() {
    std::set<std::string> seen;
    bool ok = true;
    std::string body = preprocess(file_, seen, ok);
    if (!ok) return false;
    std::string header = "#version 430 core\n";
    for (auto& d : defines_) header += "#define " + d + "\n";

    std::vector<GLuint> stages;
    if (compute_) {
        stages.push_back(compileStage(GL_COMPUTE_SHADER, header + "#define COMPUTE\n#line 1\n" + body, file_));
    } else {
        stages.push_back(compileStage(GL_VERTEX_SHADER, header + "#define VERTEX\n#line 1\n" + body, file_));
        stages.push_back(compileStage(GL_FRAGMENT_SHADER, header + "#define FRAGMENT\n#line 1\n" + body, file_));
    }
    for (GLuint s : stages)
        if (!s) {
            for (GLuint t : stages)
                if (t) glDeleteShader(t);
            return false;
        }
    GLuint p = glCreateProgram();
    for (GLuint s : stages) glAttachShader(p, s);
    glLinkProgram(p);
    for (GLuint s : stages) glDeleteShader(s);
    GLint okv = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &okv);
    if (!okv) {
        char logv[4096];
        glGetProgramInfoLog(p, sizeof(logv), nullptr, logv);
        logError("Shader %s failed to link:\n%s", file_.c_str(), logv);
        glDeleteProgram(p);
        return false;
    }
    if (prog_) glDeleteProgram(prog_);
    prog_ = p;
    locs_.clear();
    // Frame uniform block is always at binding 0 when present.
    GLuint bi = glGetUniformBlockIndex(prog_, "FrameUBO");
    if (bi != 0xFFFFFFFFu) glUniformBlockBinding(prog_, bi, 0);
    return true;
}

GLint Shader::loc(const char* name) {
    auto it = locs_.find(name);
    if (it != locs_.end()) return it->second;
    GLint l = glGetUniformLocation(prog_, name);
    locs_[name] = l;
    return l;
}

void Shader::tex(const char* n, int unit, GLuint t, GLenum target) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(target, t);
    glUniform1i(loc(n), unit);
}

void Shader::reloadAll() {
    int okc = 0, total = 0;
    for (Shader* s : registry()) {
        ++total;
        if (s->reload()) ++okc;
    }
    logInfo("Reloaded shaders: %d/%d ok", okc, total);
}
