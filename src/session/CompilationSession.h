#pragma once

#include <algorithm>
#include <filesystem>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>


#include "../parser/parser.h"
#include "FileResolver.h"
#include "../ResourcePaths.h"
#include "SourceUnit.h"
#include "../codegen/codegen.h"


inline std::string normalizePath(const std::string& rawPath) {
    if (rawPath.empty()) return "";
    std::error_code ec;
    std::filesystem::path p = std::filesystem::weakly_canonical(std::filesystem::path(rawPath), ec);
    if (ec) {
        return rawPath;
    }
    return p.string();
}

class CompilationSession {
public:
    explicit CompilationSession(std::string entryFile, std::filesystem::path projectRoot = {})
        : entryPath_(normalizePath(entryFile)), resourcePaths_(),
          fileResolver_(entryPath_, projectRoot, resourcePaths_.builtinLibrariesPath()),
          codeGenerator_(context_, resourcePaths_.runtimeSourcePath()) {}

    void loadEntry() {
        addUnit(entryPath_);
    }

    const SourceUnit* findUnit(const std::string& path) const {
        std::string canon = normalizePath(path);
        for (const auto& u : units_) {
            if (u.canonicalPath == canon) {
                return &u;
            }
        }
        return nullptr;
    }

    bool hasUnit(const std::string& path) const {
        return findUnit(path) != nullptr;
    }


    const SourceUnit& addUnit(std::string rawPath) {
        std::string canon = normalizePath(rawPath);
        if (const SourceUnit* existing = findUnit(canon)) {
            return *existing;
        }
        if (analysisStarted_ || codegenStarted_) {
            throw std::logic_error("Cannot add a source unit after analysis has started");
        }

        std::error_code ec;
        if (!std::filesystem::is_regular_file(canon, ec) || ec) {
            throw std::runtime_error("Cannot load file: " + canon);
        }

        SourceUnit unit;
        unit.canonicalPath = canon;
        unit.tokens = lexer(canon.c_str());
        units_.push_back(std::move(unit));
        return units_.back();
    }

    void parseAll() {
        if (!findUnit(entryPath_)) {
            throw std::logic_error("Load the entry file before parsing");
        }

        enum class ParseState { Visiting, Done };
        std::unordered_map<std::string, ParseState> states;
        std::vector<std::string> importStack;
        std::function<void(const std::string&)> parseUnit;
        parseUnit = [&](const std::string& rawPath) {
            const std::string path = normalizePath(rawPath);
            auto state = states.find(path);
            if (state != states.end()) {
                if (state->second == ParseState::Done) {
                    return;
                }

                const auto cycleStart = std::find(importStack.begin(), importStack.end(), path);
                std::ostringstream cycle;
                cycle << "Import cycle detected: ";
                for (auto current = cycleStart; current != importStack.end(); ++current) {
                    if (current != cycleStart) cycle << " -> ";
                    cycle << *current;
                }
                cycle << " -> " << path;
                throw std::runtime_error(cycle.str());
            }

            size_t unitIndex = units_.size();
            for (size_t i = 0; i < units_.size(); ++i) {
                if (units_[i].canonicalPath == path) {
                    unitIndex = i;
                    break;
                }
            }
            if (unitIndex == units_.size()) {
                throw std::logic_error("Source unit was not loaded before parsing: " + path);
            }

            states.emplace(path, ParseState::Visiting);
            importStack.push_back(path);
            if (!units_[unitIndex].ast.has_value()) {
                Parser parser(units_[unitIndex].tokens, context_);
                parser.parse();
                units_[unitIndex].ast = parser.getAST();
            }

            std::vector<std::string> imports;
            const ASTNode* root = units_[unitIndex].ast->getRoot();
            if (root) {
                for (const auto& child : root->children) {
                    if (child && child->type == NodeType::IMPORT_STATEMENT) {
                        imports.push_back(child->value);
                    }
                }
            }

            for (const std::string& moduleName : imports) {
                const std::string dependencyPath = fileResolver_.resolve(moduleName, path);
                addUnit(dependencyPath);
                parseUnit(dependencyPath);
            }

            importStack.pop_back();
            states[path] = ParseState::Done;
        };

        parseUnit(entryPath_);
    }

    void analyzeAll() {
        if (analysisStarted_) {
            throw std::logic_error("Semantic analysis has already started for this session");
        }
        if (!findUnit(entryPath_)) {
            throw std::logic_error("Load the entry file before semantic analysis");
        }
        for (const auto& unit : units_) {
            if (!unit.ast.has_value()) {
                throw std::logic_error("Parse all source units before semantic analysis");
            }
        }

        analysisStarted_ = true;
        for (const auto& unit : units_) {
            semantic_.setCurrentFilePath(unit.canonicalPath);
            semantic_.registerFunctionSignatures(unit.ast->getRoot());
        }

        for (const auto& unit : units_) {
            semantic_.setCurrentFilePath(unit.canonicalPath);
            semantic_.analyseRegistered(unit.ast->getRoot(), unit.canonicalPath == entryPath_);
        }
        analysisComplete_ = true;
    }

    void generateCode() {
        if (!analysisComplete_) {
            throw std::logic_error("Run semantic analysis before code generation");
        }
        if (codegenStarted_) {
            throw std::logic_error("Code generation has already started for this session");
        }

        codegenStarted_ = true;
        std::vector<const ASTNode*> roots;
        std::vector<std::string> sourceFiles;
        roots.reserve(units_.size());
        sourceFiles.reserve(units_.size());
        for (const auto& unit : units_) {
            roots.push_back(unit.ast->getRoot());
            sourceFiles.push_back(unit.canonicalPath);
        }
        codeGenerator_.generateCode(roots, sourceFiles);
        codegenComplete_ = true;
    }

    void debug() {
        codeGenerator_.debugMode();
    }

    void compileAndRun(const std::string& outputBin = "glue_program", bool execute = false,
                       const std::string& optimization = "-O2",
                       const std::vector<std::string>& linkArgs = {}) {
        if (!codegenComplete_) {
            throw std::logic_error("Generate code before compiling the program");
        }

        std::vector<std::string> cSourceFiles;
        for (const SourceUnit& unit : units_) {
            if (unit.canonicalPath == entryPath_) continue;

            std::filesystem::path cSourcePath(unit.canonicalPath);
            cSourcePath.replace_extension(".c");
            std::error_code ec;
            if (!std::filesystem::is_regular_file(cSourcePath, ec) || ec) continue;

            const std::string canonicalCSourcePath = normalizePath(cSourcePath.string());
            if (std::find(cSourceFiles.begin(), cSourceFiles.end(), canonicalCSourcePath) == cSourceFiles.end()) {
                cSourceFiles.push_back(canonicalCSourcePath);
            }
        }

        codeGenerator_.compileAndRun(outputBin, execute, optimization, cSourceFiles, linkArgs);
    }

    void runJit() {
        if (!codegenComplete_) {
            throw std::logic_error("Generate code before running the program with JIT");
        }
        codeGenerator_.runJit();
    }

    const SourceUnit& mainUnit() const {
        const SourceUnit* unit = findUnit(entryPath_);
        if (!unit) {
            throw std::logic_error("The compilation session has no entry source unit");
        }
        return *unit;
    }
    const std::string& entryPath() const { return entryPath_; }
    const std::vector<SourceUnit>& units() const { return units_; }
    void printAST() const;
    void printAST(const std::string& path) const;

    const ASTNode *get() const {
        const SourceUnit* unit = findUnit(entryPath_);
        return !unit || !unit->ast.has_value() ? nullptr : unit->ast->getRoot();
    }


private:
    std::string entryPath_;
    std::vector<SourceUnit> units_;
    ResourcePaths resourcePaths_;
    FileResolver fileResolver_;
    SemanticAnalyzer semantic_;
    llvm::LLVMContext context_;
    CodeGenerator codeGenerator_;
    bool analysisStarted_ = false;
    bool analysisComplete_ = false;
    bool codegenStarted_ = false;
    bool codegenComplete_ = false;
};