// SPDX-License-Identifier: MIT
#pragma once
#include <antlr4-runtime.h>

namespace vhdl_antlr {
// ANTLR's default context discards outer alternative numbers. Retaining them
// allows conformance tests and other parse-tree clients to inspect actual paths.
class parser_rule_context : public antlr4::ParserRuleContext {
public:
    using antlr4::ParserRuleContext::ParserRuleContext;
    size_t getAltNumber() const override { return alternative; }
    void setAltNumber(size_t value) override { alternative = value; }
    void copyFrom(antlr4::ParserRuleContext* context) override {
        antlr4::ParserRuleContext::copyFrom(context);
        alternative = context->getAltNumber();
    }

private:
    size_t alternative{0};
};
} // namespace vhdl_antlr
