#pragma once
#include "tool/annotations.h"
#include "tool/generator_plugin.h"
#include <clang/AST/Type.h>

class EnumPlugin : public GeneratorPlugin {
public:
    void on_field(const clang::FieldDecl* field, const GenContext& gc) override {
        if (gc.scope_var.empty()) return;

        const auto* enum_type = field->getType().getCanonicalType()->getAs<clang::EnumType>();
        if (!enum_type) return;

        const clang::EnumDecl* decl = enum_type->getDecl()->getDefinition();
        if (!decl) return;

        std::string names, values;
        for (const clang::EnumConstantDecl* constant : decl->enumerators()) {
            names  += "\"" + constant->getNameAsString() + "\", ";
            values += std::to_string(constant->getInitVal().getExtValue()) + ", ";
        }

        *gc.os << "        " << gc.scope_var << ".meta[\"enum_names\"] = std::vector<std::string>{" << names << "};\n";
        *gc.os << "        " << gc.scope_var << ".meta[\"enum_values\"] = std::vector<int64_t>{" << values << "};\n";
    }
};
REGISTER_GENERATOR(EnumPlugin)
