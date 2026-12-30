#pragma once

#include <memory>
#include <span>
#include <string_view>

#include "model/mesh.h"

namespace kortavo::model {

// A body made here and not in a file. A new one is a line in forms.cpp.
struct FormEntry {
    std::string_view id, label;
    void (*build)(Mesh& mesh);
};

std::span<const FormEntry> forms();
const FormEntry* findForm(std::string_view id);
// The same object each time; null for a form nobody knows.
std::shared_ptr<const Mesh> meshOf(std::string_view form);

}  // namespace kortavo::model
