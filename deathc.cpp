// deathc.cpp
// Modified from the LLVM Kaleidoscope tutorial. Build commands in Makefile.
// Updated for LLVM 23+ opaque pointers.
// v0.3: frontmatter, arbitrary template variables, auto-embed assets.
// v0.4: --static mode emits a dist/ folder instead of LLVM IR.

#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Verifier.h"
#include "llvm/IR/DerivedTypes.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <memory>
#include <fstream>
#include <sstream>
#include <filesystem>

extern "C" {
#include "md.h"
}

using namespace llvm;
namespace fs = std::filesystem;

// ============ Static mode flag ============
static bool StaticMode = false;
static std::string DistDir = "dist";

// ============ Lexer ============
enum Token {
    tok_eof = -1,
    tok_route = -2,
    tok_embed = -3,
    tok_page = -8,
    tok_get = -4,
    tok_string = -5,
    tok_identifier = -6,
    tok_number = -7
};

static std::string IdentifierStr;
static std::string StringVal;
static double NumVal;

static int gettok() {
    static int LastChar = ' ';
    while (isspace(LastChar)) LastChar = getchar();

    if (isalpha(LastChar)) {
        IdentifierStr = LastChar;
        while (isalnum((LastChar = getchar())) || LastChar == '_')
            IdentifierStr += LastChar;
        if (IdentifierStr == "route") return tok_route;
        if (IdentifierStr == "embed") return tok_embed;
        if (IdentifierStr == "page")  return tok_page;
        if (IdentifierStr == "GET")   return tok_get;
        return tok_identifier;
    }

    if (LastChar == '"') {
        StringVal.clear();
        while ((LastChar = getchar()) != '"' && LastChar != EOF)
            StringVal += LastChar;
        if (LastChar == '"') LastChar = getchar();
        return tok_string;
    }

    if (isdigit(LastChar)) {
        std::string NumStr;
        do { NumStr += LastChar; LastChar = getchar(); }
        while (isdigit(LastChar) || LastChar == '.');
        NumVal = strtod(NumStr.c_str(), nullptr);
        return tok_number;
    }

    if (LastChar == '#') {
        do LastChar = getchar();
        while (LastChar != EOF && LastChar != '\n' && LastChar != '\r');
        if (LastChar != EOF) return gettok();
    }

    if (LastChar == EOF) return tok_eof;
    int ThisChar = LastChar;
    LastChar = getchar();
    return ThisChar;
}

// ============ File helpers ============
static std::string read_file(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static bool write_file(const std::string &path, const std::string &data) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(data.data(), data.size());
    return f.good();
}

static bool ends_with(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

static bool file_exists(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    return f.good();
}

// URL path → dist file path
// "/"          → "dist/index.html"
// "/why"       → "dist/why/index.html"
// "/404"       → "dist/404.html"
// "/assets/x"  → "dist/assets/x"
static std::string url_to_dist(const std::string &url) {
    std::string p = DistDir + url;
    if (url == "/") return DistDir + "/index.html";
    // If it looks like a file (has an extension), keep as-is
    size_t slash = url.find_last_of('/');
    std::string last = (slash == std::string::npos) ? url : url.substr(slash + 1);
    if (last.find('.') != std::string::npos) {
        return p; // e.g. /assets/style.css → dist/assets/style.css
    }
    if (!p.empty() && p.back() == '/') p.pop_back();
    return p + "/index.html";
}

// ============ MIME inference ============
static std::string mime_for(const std::string &path) {
    if (ends_with(path, ".css"))   return "text/css";
    if (ends_with(path, ".js"))    return "application/javascript";
    if (ends_with(path, ".html"))  return "text/html; charset=utf-8";
    if (ends_with(path, ".svg"))   return "image/svg+xml";
    if (ends_with(path, ".png"))   return "image/png";
    if (ends_with(path, ".jpg") || ends_with(path, ".jpeg")) return "image/jpeg";
    if (ends_with(path, ".gif"))   return "image/gif";
    if (ends_with(path, ".webp"))  return "image/webp";
    if (ends_with(path, ".ico"))   return "image/x-icon";
    if (ends_with(path, ".woff2")) return "font/woff2";
    if (ends_with(path, ".woff"))  return "font/woff";
    if (ends_with(path, ".ttf"))   return "font/ttf";
    if (ends_with(path, ".json"))  return "application/json";
    if (ends_with(path, ".txt"))   return "text/plain; charset=utf-8";
    if (ends_with(path, ".xml"))   return "application/xml";
    return "application/octet-stream";
}

// ============ Frontmatter parsing ============
static void parse_frontmatter(const std::string &src,
                              std::map<std::string, std::string> &vars,
                              std::string &body) {
    if (src.size() < 4 || src.substr(0, 3) != "---") {
        body = src;
        return;
    }

    size_t start = 3;
    if (src[start] == '\r') start++;
    if (src[start] == '\n') start++;

    size_t pos = start;
    size_t end = std::string::npos;
    while (pos < src.size()) {
        size_t line_end = src.find('\n', pos);
        if (line_end == std::string::npos) line_end = src.size();
        std::string line = src.substr(pos, line_end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "---") {
            end = line_end + 1;
            break;
        }
        pos = line_end + 1;
    }

    if (end == std::string::npos) {
        body = src;
        return;
    }

    std::string fm = src.substr(start, end - start);
    std::istringstream iss(fm);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = line.substr(0, colon);
        std::string val = line.substr(colon + 1);
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t'))
            key.pop_back();
        while (!val.empty() && (val.front() == ' ' || val.front() == '\t'))
            val.erase(val.begin());
        while (!val.empty() && (val.back() == ' ' || val.back() == '\t'))
            val.pop_back();
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"')
            val = val.substr(1, val.size() - 2);
        if (!key.empty()) vars[key] = val;
    }

    body = src.substr(end);
}

// ============ Template rendering ============
static std::string render_template(const std::string &tmpl,
                                   const std::string &body,
                                   const std::map<std::string, std::string> &vars) {
    std::string out;
    size_t i = 0;
    while (i < tmpl.size()) {
        if (i + 1 < tmpl.size() && tmpl[i] == '{' && tmpl[i+1] == '{') {
            size_t end = tmpl.find("}}", i + 2);
            if (end != std::string::npos) {
                std::string key = tmpl.substr(i + 2, end - (i + 2));
                size_t a = key.find_first_not_of(" \t\r\n");
                size_t b = key.find_last_not_of(" \t\r\n");
                if (a != std::string::npos) key = key.substr(a, b - a + 1);
                if (key == "body") {
                    out += body;
                } else {
                    auto it = vars.find(key);
                    if (it != vars.end()) out += it->second;
                }
                i = end + 2;
                continue;
            }
        }
        out += tmpl[i++];
    }
    return out;
}

// ============ Global LLVM state ============
static std::unique_ptr<LLVMContext> TheContext;
static std::unique_ptr<Module> TheModule;
static std::unique_ptr<IRBuilder<>> Builder;

static FunctionCallee death_route_fn;
static FunctionCallee death_respond_fn;
static FunctionCallee death_start_fn;
static FunctionCallee death_asset_fn;

struct PendingRoute {
    std::string Method;
    std::string Path;
    Function *Handler;
};
static std::vector<PendingRoute> PendingRoutes;

struct PendingAsset {
    std::string Url;
    std::string Symbol;
    std::string Mime;
    size_t Len;
};
static std::vector<PendingAsset> PendingAssets;
static std::set<std::string> EmbeddedUrls;

// ============ Auto-embed ============
static void auto_embed_asset(const std::string &url) {
    if (EmbeddedUrls.count(url)) return;
    EmbeddedUrls.insert(url);

    std::string disk = url.substr(1);
    std::string data = read_file(disk);
    if (data.empty()) {
        fprintf(stderr, "DEATH: auto-embed failed: %s\n", disk.c_str());
        return;
    }

    if (StaticMode) {
        // Copy to dist/ instead of embedding
        std::string out = url_to_dist(url);
        fs::create_directories(fs::path(out).parent_path());
        if (write_file(out, data)) {
            fprintf(stderr, "DEATH: wrote %s (%zu bytes)\n", out.c_str(), data.size());
        } else {
            fprintf(stderr, "DEATH: failed to write %s\n", out.c_str());
        }
        return;
    }

    ArrayType *ArrTy = ArrayType::get(Type::getInt8Ty(*TheContext), data.size());
    Constant *Init = ConstantDataArray::get(
        *TheContext,
        ArrayRef<uint8_t>((const uint8_t *)data.data(), data.size()));

    std::string sym = "death_auto_" + url;
    for (auto &c : sym) if (!isalnum(c)) c = '_';

    new GlobalVariable(*TheModule, ArrTy, true,
        GlobalValue::InternalLinkage, Init, sym);
    new GlobalVariable(*TheModule, Type::getInt64Ty(*TheContext), true,
        GlobalValue::InternalLinkage,
        ConstantInt::get(Type::getInt64Ty(*TheContext), data.size()),
        sym + "_len");

    std::string mime = mime_for(url);
    PendingAssets.push_back({url, sym, mime, data.size()});
    fprintf(stderr, "DEATH: auto-embedded %s (%zu bytes, %s)\n",
            url.c_str(), data.size(), mime.c_str());
}

// ============ AST ============
class ExprAST {
public:
    virtual ~ExprAST() = default;
    virtual Value *codegen() = 0;
};

class StringExprAST : public ExprAST {
    std::string Val;
public:
    StringExprAST(std::string V) : Val(std::move(V)) {}
    Value *codegen() override;
};

class RouteAST : public ExprAST {
    std::string Method;
    std::string Path;
    std::string Body;
public:
    RouteAST(std::string M, std::string P, std::string B)
        : Method(std::move(M)), Path(std::move(P)), Body(std::move(B)) {}
    Value *codegen() override;
};

class EmbedAST : public ExprAST {
    std::string FilePath;
    std::string UrlPath;
public:
    EmbedAST(std::string F, std::string U)
        : FilePath(std::move(F)), UrlPath(std::move(U)) {}
    Value *codegen() override;
};

class PageAST : public ExprAST {
    std::string FilePath;
    std::string UrlPath;
    std::string TemplatePath;
public:
    PageAST(std::string F, std::string U, std::string T)
        : FilePath(std::move(F)), UrlPath(std::move(U)), TemplatePath(std::move(T)) {}
    Value *codegen() override;
};

// ============ Code generation ============
Value *StringExprAST::codegen() {
    return Builder->CreateGlobalString(Val);
}

Value *RouteAST::codegen() {
    if (StaticMode) {
        // Write the body to a file if it looks like a path
        std::string out = url_to_dist(Path);
        fs::create_directories(fs::path(out).parent_path());
        write_file(out, Body);
        fprintf(stderr, "DEATH: wrote %s (%zu bytes)\n", out.c_str(), Body.size());
        return nullptr;
    }

    FunctionType *HandlerTy = FunctionType::get(
        Type::getVoidTy(*TheContext),
        {PointerType::getUnqual(*TheContext), PointerType::getUnqual(*TheContext)},
        false
    );
    Function *Handler = Function::Create(
        HandlerTy, Function::InternalLinkage,
        "handler_" + Path, TheModule.get()
    );
    BasicBlock *BB = BasicBlock::Create(*TheContext, "entry", Handler);
    Builder->SetInsertPoint(BB);

    Value *ConnArg = Handler->arg_begin();
    Value *BodyStr = Builder->CreateGlobalString(Body);
    Builder->CreateCall(death_respond_fn, {ConnArg, BodyStr});
    Builder->CreateRetVoid();

    PendingRoutes.push_back({Method, Path, Handler});
    return nullptr;
}

Value *EmbedAST::codegen() {
    auto_embed_asset(UrlPath);
    return nullptr;
}

Value *PageAST::codegen() {
    std::string raw = read_file(FilePath);
    if (raw.empty()) {
        fprintf(stderr, "DEATH: cannot open page file: %s\n", FilePath.c_str());
        return nullptr;
    }

    std::map<std::string, std::string> vars;
    std::string md_body;
    if (ends_with(FilePath, ".md")) {
        parse_frontmatter(raw, vars, md_body);
    } else {
        md_body = raw;
    }

    // Auto-embed frontmatter values that look like paths
    for (auto &kv : vars) {
        const std::string &val = kv.second;
        if (!val.empty() && val[0] == '/' && val.find("://") == std::string::npos) {
            std::string disk = val.substr(1);
            if (file_exists(disk)) {
                auto_embed_asset(val);
            }
        }
    }

    std::string body;
    if (ends_with(FilePath, ".md")) {
        char *html = md_to_html(md_body.c_str(), md_body.size());
        body = html ? html : "";
        free(html);
        fprintf(stderr, "DEATH: page %s (%zu md bytes -> %zu html bytes, %zu vars)\n",
                FilePath.c_str(), md_body.size(), body.size(), vars.size());
    } else {
        body = md_body;
        fprintf(stderr, "DEATH: page %s (%zu bytes)\n", FilePath.c_str(), body.size());
    }

    if (!TemplatePath.empty()) {
        std::string tmpl = read_file(TemplatePath);
        if (tmpl.empty()) {
            fprintf(stderr, "DEATH: cannot open template: %s\n", TemplatePath.c_str());
        } else {
            body = render_template(tmpl, body, vars);
        }
    }

    if (StaticMode) {
        std::string out = url_to_dist(UrlPath);
        fs::create_directories(fs::path(out).parent_path());
        if (write_file(out, body)) {
            fprintf(stderr, "DEATH: wrote %s (%zu bytes)\n", out.c_str(), body.size());
        } else {
            fprintf(stderr, "DEATH: failed to write %s\n", out.c_str());
        }
        return nullptr;
    }

    FunctionType *HandlerTy = FunctionType::get(
        Type::getVoidTy(*TheContext),
        {PointerType::getUnqual(*TheContext), PointerType::getUnqual(*TheContext)},
        false
    );
    Function *Handler = Function::Create(
        HandlerTy, Function::InternalLinkage,
        "handler_page_" + UrlPath, TheModule.get()
    );
    BasicBlock *BB = BasicBlock::Create(*TheContext, "entry", Handler);
    Builder->SetInsertPoint(BB);

    Value *ConnArg = Handler->arg_begin();
    Value *HtmlStr = Builder->CreateGlobalString(body);
    Builder->CreateCall(death_respond_fn, {ConnArg, HtmlStr});
    Builder->CreateRetVoid();

    PendingRoutes.push_back({"GET", UrlPath, Handler});
    return nullptr;
}

// ============ Parser ============
static int CurTok;
static int getNextToken() { return CurTok = gettok(); }

static std::unique_ptr<ExprAST> ParseRoute() {
    getNextToken();
    if (CurTok != tok_get) {
        fprintf(stderr, "DEATH: expected GET after route\n");
        return nullptr;
    }
    getNextToken();
    if (CurTok != tok_string) {
        fprintf(stderr, "DEATH: expected path string\n");
        return nullptr;
    }
    std::string Path = StringVal;
    getNextToken();

    while (CurTok != tok_eof) {
        if (CurTok == tok_identifier && IdentifierStr == "do") {
            getNextToken();
            break;
        }
        getNextToken();
    }

    std::string Body;
    while (CurTok != tok_eof) {
        if (CurTok == tok_string) {
            Body = StringVal;
            getNextToken();
        } else if (CurTok == tok_identifier && IdentifierStr == "end") {
            getNextToken();
            break;
        } else {
            getNextToken();
        }
    }
    return std::make_unique<RouteAST>("GET", Path, Body);
}

static std::unique_ptr<ExprAST> ParseEmbed() {
    getNextToken();
    if (CurTok != tok_string) {
        fprintf(stderr, "DEATH: expected file path string\n");
        return nullptr;
    }
    std::string File = StringVal;
    getNextToken();
    while (CurTok != tok_eof && !(CurTok == tok_identifier && IdentifierStr == "as"))
        getNextToken();
    getNextToken();
    if (CurTok != tok_string) {
        fprintf(stderr, "DEATH: expected url string\n");
        return nullptr;
    }
    std::string Url = StringVal;
    getNextToken();
    return std::make_unique<EmbedAST>(File, Url);
}

static std::unique_ptr<ExprAST> ParsePage() {
    getNextToken();
    if (CurTok != tok_string) {
        fprintf(stderr, "DEATH: expected file path after page\n");
        return nullptr;
    }
    std::string File = StringVal;
    getNextToken();

    while (CurTok != tok_eof &&
           !(CurTok == tok_identifier && IdentifierStr == "at"))
        getNextToken();
    getNextToken();

    if (CurTok != tok_string) {
        fprintf(stderr, "DEATH: expected URL after at\n");
        return nullptr;
    }
    std::string Url = StringVal;
    getNextToken();

    std::string Tmpl;
    while (CurTok != tok_eof && CurTok != tok_page && CurTok != tok_route &&
           CurTok != tok_embed) {
        if (CurTok == tok_identifier && IdentifierStr == "template") {
            getNextToken();
            if (CurTok == tok_string) {
                Tmpl = StringVal;
                getNextToken();
            }
            break;
        }
        getNextToken();
    }

    return std::make_unique<PageAST>(File, Url, Tmpl);
}

// ============ Main ============
int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "Usage: deathc <input.dth> <output> [--static]\n");
        return 1;
    }

    // Parse flags
    std::string InputFile = argv[1];
    std::string OutputFile = argv[2];
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--static") == 0) {
            StaticMode = true;
        } else if (strcmp(argv[i], "--dist") == 0 && i + 1 < argc) {
            DistDir = argv[++i];
        }
    }

    FILE *in = freopen(InputFile.c_str(), "r", stdin);
    if (!in) { perror("freopen"); return 1; }

    TheContext = std::make_unique<LLVMContext>();
    TheModule = std::make_unique<Module>("death", *TheContext);
    Builder = std::make_unique<IRBuilder<>>(*TheContext);

    Type *VoidTy = Type::getVoidTy(*TheContext);
    Type *PtrTy = PointerType::getUnqual(*TheContext);
    Type *Int32Ty = Type::getInt32Ty(*TheContext);
    Type *Int64Ty = Type::getInt64Ty(*TheContext);

    death_route_fn = TheModule->getOrInsertFunction(
        "death_route",
        FunctionType::get(VoidTy, {PtrTy, PtrTy, PtrTy}, false)
    );
    death_respond_fn = TheModule->getOrInsertFunction(
        "death_respond",
        FunctionType::get(VoidTy, {PtrTy, PtrTy}, false)
    );
    death_start_fn = TheModule->getOrInsertFunction(
        "death_start",
        FunctionType::get(VoidTy, {Int32Ty}, false)
    );
    death_asset_fn = TheModule->getOrInsertFunction(
        "death_asset_register",
        FunctionType::get(VoidTy, {PtrTy, PtrTy, Int64Ty, PtrTy}, false)
    );

    getNextToken();
    while (CurTok != tok_eof) {
        if (CurTok == tok_route) {
            auto R = ParseRoute();
            if (R) R->codegen();
        } else if (CurTok == tok_embed) {
            auto E = ParseEmbed();
            if (E) E->codegen();
        } else if (CurTok == tok_page) {
            auto P = ParsePage();
            if (P) P->codegen();
        } else {
            getNextToken();
        }
    }

    if (StaticMode) {
        // No LLVM output — dist/ folder is the deliverable
        fprintf(stderr, "DEATH: static build complete -> %s/\n", DistDir.c_str());
        return 0;
    }

    FunctionType *MainTy = FunctionType::get(Int32Ty, {}, false);
    Function *Main = Function::Create(
        MainTy, Function::ExternalLinkage, "main", TheModule.get()
    );
    BasicBlock *BB = BasicBlock::Create(*TheContext, "entry", Main);
    Builder->SetInsertPoint(BB);

    for (auto &A : PendingAssets) {
        Value *UrlStr = Builder->CreateGlobalString(A.Url);
        Value *MimeStr = Builder->CreateGlobalString(A.Mime);
        GlobalVariable *DataGV = TheModule->getNamedGlobal(A.Symbol);
        GlobalVariable *LenGV = TheModule->getNamedGlobal(A.Symbol + "_len");
        Value *DataPtr = Builder->CreatePointerCast(DataGV, PtrTy);
        Value *Len = Builder->CreateLoad(Int64Ty, LenGV);
        Builder->CreateCall(death_asset_fn, {UrlStr, DataPtr, Len, MimeStr});
    }

    for (auto &R : PendingRoutes) {
        Value *MethodStr = Builder->CreateGlobalString(R.Method);
        Value *PathStr = Builder->CreateGlobalString(R.Path);
        Builder->CreateCall(death_route_fn, {MethodStr, PathStr, R.Handler});
    }

    Builder->CreateCall(death_start_fn,
        {ConstantInt::get(Int32Ty, 8080)});
    Builder->CreateRet(ConstantInt::get(Int32Ty, 0));

    std::string IRFile = OutputFile + ".ll";
    std::error_code EC;
    raw_fd_ostream out(IRFile, EC);
    TheModule->print(out, nullptr);

    fprintf(stderr, "DEATH: generated %s\n", IRFile.c_str());
    return 0;
}