// -*- coding: windows-1251 -*-
#include <iostream>
#include <fstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <stdexcept>
#include <cctype>

class Interpreter {
    std::unordered_map<std::string, long long> vars;

    // Состояние компилятора выражений
    struct Token {
        enum Type { NUM, IDENT, OP, LPAREN, RPAREN, END } type;
        std::string text;
    };

    std::vector<Token> exprTokens;
    size_t             exprPos = 0;
    std::vector<std::string> exprOutput;
    long long          exprTempCounter = 0;
    size_t             currentLineNo = 0;
    std::vector<std::string>* tempRecorder = nullptr;

    // Дерево программы
    struct SourceLine {
        size_t no;
        std::string text;
    };

    struct Node {
        enum Kind { SIMPLE, WHILE, IF } kind = SIMPLE;
        size_t lineNo = 0;
        std::string text;                  // SIMPLE: вся строка; WHILE/IF: условие
        std::vector<Node> body;            // тело WHILE и then IF
        std::vector<Node> elseBody;        // тело else
    };

    enum StopMode { STOP_NONE, STOP_BRACE, STOP_ELSE };

public:
    //  Основной цикл
    void run(const std::string& filename) {
        std::ifstream file(filename);
        if (!file) throw std::runtime_error("cannot open file: " + filename);

        std::vector<SourceLine> lines;
        std::string raw;
        size_t lineNo = 0;
        while (std::getline(file, raw)) {
            ++lineNo;
            std::string s = trim(stripComment(raw));
            if (s.empty()) continue;
            lines.push_back({ lineNo, s });
        }

        size_t idx = 0;
        std::vector<Node> program = parseBlock(lines, idx, STOP_NONE);
        execBlock(program);
    }

private:
    // Утилиты
    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }
    static std::string stripComment(const std::string& s) {
        size_t p = s.find('#');
        return (p == std::string::npos) ? s : s.substr(0, p);
    }
    static std::string upper(std::string s) {
        for (auto& c : s) c = (char)std::toupper((unsigned char)c);
        return s;
    }
    static bool isValidName(const std::string& t) {
        if (t.empty()) return false;
        if (!(std::isalpha((unsigned char)t[0]) || t[0] == '_')) return false;
        for (char c : t)
            if (!(std::isalnum((unsigned char)c) || c == '_')) return false;
        return true;
    }
    static size_t firstWordEnd(const std::string& s) {
        size_t i = 0;
        while (i < s.size() &&
            (std::isalnum((unsigned char)s[i]) || s[i] == '_')) ++i;
        return i;
    }
    static std::string extractFirstWord(const std::string& s) {
        return upper(s.substr(0, firstWordEnd(s)));
    }
    static bool isInstructionKeyword(const std::string& op) {
        static const std::unordered_set<std::string> kws = {
            "INPUT","OUTPUT","PRINT","NOT","LNOT",
            "ADD","SUB","MUL","DIV","MOD",
            "AND","OR","XOR","SHL","SHR",
            "EQ","NEQ","NE","LT","GT","LE","LEQ","GE","GEQ",
            "LAND","LOR"
        };
        return kws.count(op) > 0;
    }

    // Разбор дерева
    std::vector<Node> parseBlock(const std::vector<SourceLine>& lines,
        size_t& idx, StopMode mode) {
        std::vector<Node> result;
        while (idx < lines.size()) {
            const SourceLine& L = lines[idx];
            const std::string& t = L.text;

            if (t == "}") {
                if (mode == STOP_BRACE) { ++idx; return result; }
                if (mode == STOP_ELSE)
                    throw std::runtime_error("line " + std::to_string(L.no) +
                        ": 'if' requires an 'else' branch");
                throw std::runtime_error("line " + std::to_string(L.no) +
                    ": unexpected '}'");
            }
            if (t == "} else {") {
                if (mode == STOP_ELSE) { ++idx; return result; }
                throw std::runtime_error("line " + std::to_string(L.no) +
                    ": unexpected '} else {'");
            }

            std::string first = extractFirstWord(t);
            if (first == "WHILE" || first == "IF") {
                if (t.back() != '{')
                    throw std::runtime_error("line " + std::to_string(L.no) +
                        ": '" + (first == "WHILE" ? std::string("while")
                            : std::string("if")) +
                        "' must be followed by an expression and '{'");

                size_t kwEnd = firstWordEnd(t);
                std::string cond = trim(t.substr(kwEnd, t.size() - kwEnd - 1));
                if (cond.empty())
                    throw std::runtime_error("line " + std::to_string(L.no) +
                        ": empty condition");

                Node n;
                n.kind = (first == "WHILE") ? Node::WHILE : Node::IF;
                n.lineNo = L.no;
                n.text = cond;
                ++idx;

                if (n.kind == Node::WHILE) {
                    n.body = parseBlock(lines, idx, STOP_BRACE);
                }
                else {
                    n.body = parseBlock(lines, idx, STOP_ELSE);
                    n.elseBody = parseBlock(lines, idx, STOP_BRACE);
                }
                result.push_back(std::move(n));
                continue;
            }

            if (t.back() != ';')
                throw std::runtime_error("line " + std::to_string(L.no) +
                    ": missing ';' at end of statement");

            Node n;
            n.kind = Node::SIMPLE;
            n.lineNo = L.no;
            n.text = t;
            result.push_back(std::move(n));
            ++idx;
        }
        if (mode != STOP_NONE)
            throw std::runtime_error("unexpected end of file: missing '}'");
        return result;
    }

    // Исполнение дерева
    void execBlock(const std::vector<Node>& nodes) {
        for (const auto& n : nodes) execNode(n);
    }

    void execNode(const Node& n) {
        switch (n.kind) {
        case Node::SIMPLE:
            executeStatementLine(n.text, n.lineNo);
            break;
        case Node::WHILE:
            while (evalExpr(n.text, n.lineNo) != 0)
                execBlock(n.body);
            break;
        case Node::IF:
            if (evalExpr(n.text, n.lineNo) != 0)
                execBlock(n.body);
            else
                execBlock(n.elseBody);
            break;
        }
    }

    void executeStatementLine(const std::string& s, size_t lineNo) {
        std::string first = extractFirstWord(s);
        if (isInstructionKeyword(first)) {
            executeLine(s, lineNo);
        }
        else {
            if (s.back() != ';')
                throw std::runtime_error("line " + std::to_string(lineNo) +
                    ": missing ';' at end of statement");
            std::string body = trim(s.substr(0, s.size() - 1));
            if (body.empty())
                throw std::runtime_error("line " + std::to_string(lineNo) +
                    ": empty statement");
            executeExpression(body, lineNo);
        }
    }

    // Операнды
    long long parseOperand(const std::string& raw, size_t lineNo) {
        std::string t = trim(raw);
        if (t.empty())
            throw std::runtime_error("line " + std::to_string(lineNo) +
                ": empty operand");

        bool isNum = true;
        size_t i = 0;
        if (t[0] == '+' || t[0] == '-') i = 1;
        if (i >= t.size()) isNum = false;
        for (; i < t.size() && isNum; ++i)
            if (!std::isdigit((unsigned char)t[i])) isNum = false;

        if (isNum) return std::stoll(t);

        if (!isValidName(t))
            throw std::runtime_error("line " + std::to_string(lineNo) +
                ": invalid operand '" + t + "'");

        auto it = vars.find(t);
        if (it == vars.end())
            throw std::runtime_error("line " + std::to_string(lineNo) +
                ": undefined variable '" + t + "'");
        return it->second;
    }

    void setVariable(const std::string& raw, long long v, size_t lineNo) {
        std::string t = trim(raw);
        if (!isValidName(t))
            throw std::runtime_error("line " + std::to_string(lineNo) +
                ": invalid destination '" + t + "'");
        vars[t] = v;
    }

    // Исполнитель инструкций
    void executeLine(const std::string& line, size_t lineNo) {
        if (line.back() != ';')
            throw std::runtime_error("line " + std::to_string(lineNo) +
                ": missing ';' at end of statement");

        std::string body = trim(line.substr(0, line.size() - 1));
        if (body.empty())
            throw std::runtime_error("line " + std::to_string(lineNo) +
                ": empty statement");

        size_t sp = body.find_first_of(" \t");
        std::string op, rest;
        if (sp == std::string::npos) { op = body; rest = ""; }
        else { op = body.substr(0, sp); rest = trim(body.substr(sp + 1)); }
        op = upper(op);

        if (op == "OUTPUT" || op == "PRINT") {
            std::cout << parseOperand(rest, lineNo) << "\n";
            return;
        }
        if (op == "NOT" || op == "LNOT") {
            long long v = parseOperand(rest, lineNo);
            long long res = (op == "NOT") ? ~v : (v == 0 ? 1 : 0);
            setVariable(rest, res, lineNo);
            return;
        }

        size_t comma = rest.find(',');
        if (comma == std::string::npos)
            throw std::runtime_error("line " + std::to_string(lineNo) +
                ": expected ',' between operands");

        std::string op1 = trim(rest.substr(0, comma));
        std::string op2 = trim(rest.substr(comma + 1));
        if (op1.empty() || op2.empty())
            throw std::runtime_error("line " + std::to_string(lineNo) +
                ": missing operand");

        if (op == "INPUT") {
            long long v = parseOperand(op2, lineNo);
            setVariable(op1, v, lineNo);
            return;
        }

        long long a = parseOperand(op1, lineNo);
        long long b = parseOperand(op2, lineNo);
        long long res = 0;

        if (op == "ADD") res = a + b;
        else if (op == "SUB") res = a - b;
        else if (op == "MUL") res = a * b;
        else if (op == "DIV") {
            if (b == 0) throw std::runtime_error("line " + std::to_string(lineNo) +
                ": division by zero");
            res = a / b;
        }
        else if (op == "MOD") {
            if (b == 0) throw std::runtime_error("line " + std::to_string(lineNo) +
                ": modulo by zero");
            res = a % b;
        }
        else if (op == "AND")  res = a & b;
        else if (op == "OR")   res = a | b;
        else if (op == "XOR")  res = a ^ b;
        else if (op == "SHL")  res = a << b;
        else if (op == "SHR")  res = a >> b;
        else if (op == "EQ")   res = (a == b);
        else if (op == "NEQ" || op == "NE") res = (a != b);
        else if (op == "LT")   res = (a < b);
        else if (op == "GT")   res = (a > b);
        else if (op == "LE" || op == "LEQ") res = (a <= b);
        else if (op == "GE" || op == "GEQ") res = (a >= b);
        else if (op == "LAND") res = (a != 0 && b != 0);
        else if (op == "LOR")  res = (a != 0 || b != 0);
        else throw std::runtime_error("line " + std::to_string(lineNo) +
            ": unknown operation '" + op + "'");

        setVariable(op1, res, lineNo);
    }

    // Компилятор выражений
    std::string newTemp() {
        while (true) {
            std::string name = "_t" + std::to_string(exprTempCounter++);
            if (vars.find(name) == vars.end()) {
                if (tempRecorder) tempRecorder->push_back(name);
                return name;
            }
        }
    }

    void emit(const std::string& s) {
        exprOutput.push_back(s);
    }

    std::string emitBinary(const std::string& iop,
        const std::string& lhs,
        const std::string& rhs) {
        std::string t = newTemp();
        emit("INPUT " + t + ", " + lhs + ";");
        emit(iop + " " + t + ", " + rhs + ";");
        return t;
    }

    std::vector<Token> tokenizeExpr(const std::string& s, size_t lineNo) {
        std::vector<Token> out;
        size_t i = 0;
        while (i < s.size()) {
            unsigned char c = (unsigned char)s[i];
            if (std::isspace(c)) { ++i; continue; }

            if (std::isdigit(c)) {
                size_t j = i;
                while (j < s.size() && std::isdigit((unsigned char)s[j])) ++j;
                out.push_back({ Token::NUM, s.substr(i, j - i) });
                i = j;
                continue;
            }
            if (std::isalpha(c) || c == '_') {
                size_t j = i;
                while (j < s.size() &&
                    (std::isalnum((unsigned char)s[j]) || s[j] == '_')) ++j;
                out.push_back({ Token::IDENT, s.substr(i, j - i) });
                i = j;
                continue;
            }
            if (c == '(') { out.push_back({ Token::LPAREN, "(" }); ++i; continue; }
            if (c == ')') { out.push_back({ Token::RPAREN, ")" }); ++i; continue; }

            if (i + 1 < s.size()) {
                std::string two = s.substr(i, 2);
                static const std::unordered_set<std::string> twoOps = {
                    "==","!=","<=",">=","<<",">>","&&","||"
                };
                if (twoOps.count(two)) {
                    out.push_back({ Token::OP, two });
                    i += 2;
                    continue;
                }
            }
            static const std::string singleOps = "+-*/%&|^<>!~";
            if (singleOps.find((char)c) != std::string::npos) {
                out.push_back({ Token::OP, std::string(1, (char)c) });
                ++i;
                continue;
            }
            throw std::runtime_error(
                "line " + std::to_string(lineNo) +
                ": unexpected character '" + std::string(1, (char)c) +
                "' in expression");
        }
        out.push_back({ Token::END, "" });
        return out;
    }

    const Token& peek() const { return exprTokens[exprPos]; }
    const Token& consume() { return exprTokens[exprPos++]; }
    bool checkOp(const std::string& op) const {
        return exprTokens[exprPos].type == Token::OP &&
            exprTokens[exprPos].text == op;
    }

    std::string parseExpression() { return parseLogicalOr(); }

    std::string parseLogicalOr() {
        std::string left = parseLogicalAnd();
        while (checkOp("||")) {
            consume();
            std::string right = parseLogicalAnd();
            left = emitBinary("LOR", left, right);
        }
        return left;
    }
    std::string parseLogicalAnd() {
        std::string left = parseBitOr();
        while (checkOp("&&")) {
            consume();
            std::string right = parseBitOr();
            left = emitBinary("LAND", left, right);
        }
        return left;
    }
    std::string parseBitOr() {
        std::string left = parseBitXor();
        while (checkOp("|")) {
            consume();
            std::string right = parseBitXor();
            left = emitBinary("OR", left, right);
        }
        return left;
    }
    std::string parseBitXor() {
        std::string left = parseBitAnd();
        while (checkOp("^")) {
            consume();
            std::string right = parseBitAnd();
            left = emitBinary("XOR", left, right);
        }
        return left;
    }
    std::string parseBitAnd() {
        std::string left = parseEquality();
        while (checkOp("&")) {
            consume();
            std::string right = parseEquality();
            left = emitBinary("AND", left, right);
        }
        return left;
    }
    std::string parseEquality() {
        std::string left = parseRelational();
        while (checkOp("==") || checkOp("!=")) {
            std::string op = consume().text;
            std::string right = parseRelational();
            left = emitBinary(op == "==" ? "EQ" : "NEQ", left, right);
        }
        return left;
    }
    std::string parseRelational() {
        std::string left = parseShift();
        while (checkOp("<") || checkOp(">") ||
            checkOp("<=") || checkOp(">=")) {
            std::string op = consume().text;
            std::string right = parseShift();
            std::string iop;
            if (op == "<")  iop = "LT";
            else if (op == ">")  iop = "GT";
            else if (op == "<=") iop = "LE";
            else                 iop = "GE";
            left = emitBinary(iop, left, right);
        }
        return left;
    }
    std::string parseShift() {
        std::string left = parseAdditive();
        while (checkOp("<<") || checkOp(">>")) {
            std::string op = consume().text;
            std::string right = parseAdditive();
            left = emitBinary(op == "<<" ? "SHL" : "SHR", left, right);
        }
        return left;
    }
    std::string parseAdditive() {
        std::string left = parseMultiplicative();
        while (checkOp("+") || checkOp("-")) {
            std::string op = consume().text;
            std::string right = parseMultiplicative();
            left = emitBinary(op == "+" ? "ADD" : "SUB", left, right);
        }
        return left;
    }
    std::string parseMultiplicative() {
        std::string left = parseUnary();
        while (checkOp("*") || checkOp("/") || checkOp("%")) {
            std::string op = consume().text;
            std::string right = parseUnary();
            std::string iop;
            if (op == "*") iop = "MUL";
            else if (op == "/") iop = "DIV";
            else                iop = "MOD";
            left = emitBinary(iop, left, right);
        }
        return left;
    }
    std::string parseUnary() {
        if (checkOp("-")) {
            consume();
            std::string v = parseUnary();
            std::string t = newTemp();
            emit("INPUT " + t + ", 0;");
            emit("SUB " + t + ", " + v + ";");
            return t;
        }
        if (checkOp("+")) { consume(); return parseUnary(); }
        if (checkOp("!")) {
            consume();
            std::string v = parseUnary();
            std::string t = newTemp();
            emit("INPUT " + t + ", " + v + ";");
            emit("LNOT " + t + ";");
            return t;
        }
        if (checkOp("~")) {
            consume();
            std::string v = parseUnary();
            std::string t = newTemp();
            emit("INPUT " + t + ", " + v + ";");
            emit("NOT " + t + ";");
            return t;
        }
        return parsePrimary();
    }
    std::string parsePrimary() {
        const Token& tok = peek();
        if (tok.type == Token::NUM) {
            std::string text = tok.text;
            consume();
            return text;
        }
        if (tok.type == Token::IDENT) {
            std::string name = tok.text;
            if (vars.find(name) == vars.end())
                throw std::runtime_error(
                    "line " + std::to_string(currentLineNo) +
                    ": undefined variable '" + name + "'");
            consume();
            return name;
        }
        if (tok.type == Token::LPAREN) {
            consume();
            std::string inner = parseExpression();
            if (peek().type != Token::RPAREN)
                throw std::runtime_error(
                    "line " + std::to_string(currentLineNo) +
                    ": expected ')'");
            consume();
            return inner;
        }
        throw std::runtime_error(
            "line " + std::to_string(currentLineNo) +
            ": unexpected token '" + tok.text + "'");
    }

    // Compile expression (без присваивания). Возвращает имя результата
    std::string compileExpr(const std::string& exprStr, size_t lineNo) {
        exprTokens = tokenizeExpr(exprStr, lineNo);
        exprPos = 0;
        currentLineNo = lineNo;
        std::string result = parseExpression();
        if (peek().type != Token::END)
            throw std::runtime_error(
                "line " + std::to_string(lineNo) +
                ": unexpected token '" + peek().text + "'");
        return result;
    }

    // evaluate expression -> long long
    long long evalExpr(const std::string& exprStr, size_t lineNo) {
        auto savedTokens = std::move(exprTokens);
        size_t savedPos = exprPos;
        auto savedOutput = std::move(exprOutput);
        size_t savedLine = currentLineNo;
        auto savedRecorder = tempRecorder;

        exprTokens.clear();
        exprPos = 0;
        exprOutput.clear();
        std::vector<std::string> created;
        tempRecorder = &created;

        long long value = 0;
        try {
            std::string result = compileExpr(exprStr, lineNo);
            std::string tmp = newTemp();
            emit("INPUT " + tmp + ", " + result + ";");
            for (const auto& ins : exprOutput)
                executeLine(ins, lineNo);
            value = vars[tmp];
        }
        catch (...) {
            tempRecorder = savedRecorder;
            for (auto& n : created) vars.erase(n);
            exprTokens = std::move(savedTokens);
            exprPos = savedPos;
            exprOutput = std::move(savedOutput);
            currentLineNo = savedLine;
            throw;
        }

        tempRecorder = savedRecorder;
        for (auto& n : created) vars.erase(n);
        exprTokens = std::move(savedTokens);
        exprPos = savedPos;
        exprOutput = std::move(savedOutput);
        currentLineNo = savedLine;
        return value;
    }

    // execute expression statement (с '=' или как вывод)
    void executeExpression(const std::string& body, size_t lineNo) {
        auto savedTokens = std::move(exprTokens);
        size_t savedPos = exprPos;
        auto savedOutput = std::move(exprOutput);
        size_t savedLine = currentLineNo;
        auto savedRecorder = tempRecorder;

        exprTokens.clear();
        exprPos = 0;
        exprOutput.clear();
        currentLineNo = lineNo;
        std::vector<std::string> created;
        tempRecorder = &created;

        try {
            // 1) ищем присваивание на верхнем уровне
            std::string lhs;
            std::string exprStr = body;
            bool hasAssign = false;
            int depth = 0;
            for (size_t i = 0; i < body.size(); ++i) {
                char c = body[i];
                if (c == '(') ++depth;
                else if (c == ')') { if (depth > 0) --depth; }
                else if (c == '=' && depth == 0) {
                    bool isCmp = false;
                    if (i + 1 < body.size() && body[i + 1] == '=') isCmp = true;
                    if (i > 0 && (body[i - 1] == '!' ||
                        body[i - 1] == '<' ||
                        body[i - 1] == '>')) isCmp = true;
                    if (!isCmp) {
                        hasAssign = true;
                        lhs = trim(body.substr(0, i));
                        exprStr = body.substr(i + 1);
                        break;
                    }
                }
            }
            if (hasAssign && !isValidName(lhs))
                throw std::runtime_error(
                    "line " + std::to_string(lineNo) +
                    ": invalid assignment target '" + lhs + "'");

            // 2) токенизация и разбор
            std::string result = compileExpr(exprStr, lineNo);

            // 3) финальная инструкция
            if (hasAssign) {
                if (result != lhs)
                    emit("INPUT " + lhs + ", " + result + ";");
            }
            else {
                emit("OUTPUT " + result + ";");
            }

            // 4) выполняем сгенерированные инструкции
            for (const auto& ins : exprOutput)
                executeLine(ins, lineNo);
        }
        catch (...) {
            tempRecorder = savedRecorder;
            for (auto& n : created) vars.erase(n);
            exprTokens = std::move(savedTokens);
            exprPos = savedPos;
            exprOutput = std::move(savedOutput);
            currentLineNo = savedLine;
            throw;
        }

        tempRecorder = savedRecorder;
        for (auto& n : created) vars.erase(n);
        exprTokens = std::move(savedTokens);
        exprPos = savedPos;
        exprOutput = std::move(savedOutput);
        currentLineNo = savedLine;
    }
};

int main(int argc, char** argv) {
    std::string file = (argc > 1) ? argv[1] : "../program.txt";
    Interpreter interp;
    try {
        interp.run(file);
    }
    catch (const std::exception& e) {
        std::cerr << "Fatal: " << e.what() << "\n";
        return 1;
    }
    return 0;
}