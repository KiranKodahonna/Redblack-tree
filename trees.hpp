#pragma once
#include <algorithm>
#include <climits>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

struct VisNode {
    int id;               // Unique node ID for SVG edges
    int parentId;         // -1 if root
    std::string label;    // Primary text inside circle (key, [lo,hi], sum)
    std::string subLabel; // Secondary badge below circle (bf, max, range, deg)
    std::string color;    // Hex fill color (#ef4444, #0f172a, #2563eb, etc.)
    int depth;
    double x;             // Horizontal slot
};

struct Frame {
    std::string action;
    std::vector<VisNode> nodes;
};

inline std::string escapeJson(const std::string& s) {
    std::ostringstream o;
    for (char c : s) {
        switch (c) {
            case '"':  o << "\\\""; break;
            case '\\': o << "\\\\"; break;
            case '\n': o << "\\n";  break;
            case '\r': o << "\\r";  break;
            case '\t': o << "\\t";  break;
            default:   o << c;      break;
        }
    }
    return o.str();
}

inline std::string framesToJson(const std::vector<Frame>& frames) {
    std::ostringstream out;
    out << "[";
    for (size_t i = 0; i < frames.size(); ++i) {
        if (i > 0) out << ",";
        out << "{\"action\":\"" << escapeJson(frames[i].action) << "\",\"nodes\":[";
        for (size_t j = 0; j < frames[i].nodes.size(); ++j) {
            const auto& n = frames[i].nodes[j];
            if (j > 0) out << ",";
            out << "{\"id\":" << n.id
                << ",\"parent\":" << n.parentId
                << ",\"label\":\"" << escapeJson(n.label) << "\""
                << ",\"sub\":\"" << escapeJson(n.subLabel) << "\""
                << ",\"color\":\"" << escapeJson(n.color) << "\""
                << ",\"depth\":" << n.depth
                << ",\"x\":" << n.x << "}";
        }
        out << "]}";
    }
    out << "]";
    return out.str();
}

class ITreeVisualizer {
public:
    std::vector<Frame> frames;
    virtual ~ITreeVisualizer() = default;
    virtual void clear() = 0;
    virtual void insertRaw(const std::string& rawInput) = 0;
    virtual void deleteRaw(const std::string& rawInput) = 0;

    std::string getFramesJson() const {
        return framesToJson(frames);
    }

protected:
    static bool parseSingleInt(const std::string& s, int& out) {
        try {
            size_t idx = 0;
            int v = std::stoi(s, &idx);
            if (idx == 0) return false;
            out = v;
            return true;
        } catch (...) {
            return false;
        }
    }

    static bool parseInterval(const std::string& s, int& lo, int& hi) {
        size_t dash = s.find('-', (s.size() > 0 && s[0] == '-') ? 1 : 0);
        if (dash == std::string::npos) dash = s.find(',');
        if (dash == std::string::npos) {
            if (!parseSingleInt(s, lo)) return false;
            hi = lo + 5; // Default width 5 if user types a single number
            return true;
        }
        try {
            lo = std::stoi(s.substr(0, dash));
            hi = std::stoi(s.substr(dash + 1));
            if (lo > hi) std::swap(lo, hi);
            return true;
        } catch (...) {
            return false;
        }
    }
};

// ============================================================================
// 1. RED-BLACK TREE
// ============================================================================
class RBTreeViz : public ITreeVisualizer {
    enum class Color { RED, BLACK };
    struct Node {
        int id, key;
        Color color = Color::RED;
        Node *left = nullptr, *right = nullptr, *parent = nullptr;
        Node(int i, int k) : id(i), key(k) {}
    };
    Node* root = nullptr;
    int nextId = 1;

    void destroy(Node* n) {
        if (!n) return;
        destroy(n->left);
        destroy(n->right);
        delete n;
    }
    static bool isRed(Node* n) { return n && n->color == Color::RED; }

    int collect(Node* n, int depth, int idx, std::vector<VisNode>& out) {
        if (!n) return idx;
        idx = collect(n->left, depth + 1, idx, out);
        int pid = n->parent ? n->parent->id : -1;
        std::string col = (n->color == Color::RED) ? "#ef4444" : "#0f172a";
        out.push_back({n->id, pid, std::to_string(n->key),
                       (n->color == Color::RED ? "R" : "B"), col, depth, static_cast<double>(idx++)});
        return collect(n->right, depth + 1, idx, out);
    }

    void record(const std::string& act) {
        Frame f{act, {}};
        collect(root, 0, 0, f.nodes);
        frames.push_back(std::move(f));
    }

    void rotateLeft(Node* x) {
        Node* y = x->right;
        if (!y) return;
        x->right = y->left;
        if (y->left) y->left->parent = x;
        y->parent = x->parent;
        if (!x->parent) root = y;
        else if (x == x->parent->left) x->parent->left = y;
        else x->parent->right = y;
        y->left = x;
        x->parent = y;
        record("Left rotation around " + std::to_string(x->key));
    }

    void rotateRight(Node* y) {
        Node* x = y->left;
        if (!x) return;
        y->left = x->right;
        if (x->right) x->right->parent = y;
        x->parent = y->parent;
        if (!y->parent) root = x;
        else if (y == y->parent->right) y->parent->right = x;
        else y->parent->left = x;
        x->right = y;
        y->parent = x;
        record("Right rotation around " + std::to_string(y->key));
    }

    void insertFixup(Node* z) {
        while (z->parent && z->parent->color == Color::RED) {
            Node* gp = z->parent->parent;
            if (!gp) break;
            if (z->parent == gp->left) {
                Node* u = gp->right;
                if (isRed(u)) {
                    z->parent->color = Color::BLACK;
                    u->color = Color::BLACK;
                    gp->color = Color::RED;
                    z = gp;
                    record("Recolored parent, uncle, and grandparent");
                } else {
                    if (z == z->parent->right) { z = z->parent; rotateLeft(z); }
                    z->parent->color = Color::BLACK;
                    gp->color = Color::RED;
                    rotateRight(gp);
                }
            } else {
                Node* u = gp->left;
                if (isRed(u)) {
                    z->parent->color = Color::BLACK;
                    u->color = Color::BLACK;
                    gp->color = Color::RED;
                    z = gp;
                    record("Recolored parent, uncle, and grandparent");
                } else {
                    if (z == z->parent->left) { z = z->parent; rotateRight(z); }
                    z->parent->color = Color::BLACK;
                    gp->color = Color::RED;
                    rotateLeft(gp);
                }
            }
        }
        if (root && root->color != Color::BLACK) {
            root->color = Color::BLACK;
            record("Set root to BLACK");
        }
    }

    void transplant(Node* u, Node* v) {
        if (!u->parent) root = v;
        else if (u == u->parent->left) u->parent->left = v;
        else u->parent->right = v;
        if (v) v->parent = u->parent;
    }

    void deleteFixup(Node* x, Node* parent, bool xIsLeft) {
        while (x != root && !isRed(x) && parent) {
            if (xIsLeft) {
                Node* w = parent->right;
                if (isRed(w)) {
                    w->color = Color::BLACK;
                    parent->color = Color::RED;
                    rotateLeft(parent);
                    w = parent->right;
                }
                if (!w || (!isRed(w->left) && !isRed(w->right))) {
                    if (w) w->color = Color::RED;
                    x = parent;
                    xIsLeft = (parent->parent && parent == parent->parent->left);
                    parent = parent->parent;
                    record("Delete fixup: recolored sibling RED");
                } else {
                    if (!isRed(w->right)) {
                        if (w->left) w->left->color = Color::BLACK;
                        w->color = Color::RED;
                        rotateRight(w);
                        w = parent->right;
                    }
                    if (w) {
                        w->color = parent->color;
                        if (w->right) w->right->color = Color::BLACK;
                    }
                    parent->color = Color::BLACK;
                    rotateLeft(parent);
                    x = root;
                    break;
                }
            } else {
                Node* w = parent->left;
                if (isRed(w)) {
                    w->color = Color::BLACK;
                    parent->color = Color::RED;
                    rotateRight(parent);
                    w = parent->left;
                }
                if (!w || (!isRed(w->right) && !isRed(w->left))) {
                    if (w) w->color = Color::RED;
                    x = parent;
                    xIsLeft = (parent->parent && parent == parent->parent->left);
                    parent = parent->parent;
                    record("Delete fixup: recolored sibling RED");
                } else {
                    if (!isRed(w->left)) {
                        if (w->right) w->right->color = Color::BLACK;
                        w->color = Color::RED;
                        rotateLeft(w);
                        w = parent->left;
                    }
                    if (w) {
                        w->color = parent->color;
                        if (w->left) w->left->color = Color::BLACK;
                    }
                    parent->color = Color::BLACK;
                    rotateRight(parent);
                    x = root;
                    break;
                }
            }
        }
        if (x) {
            x->color = Color::BLACK;
            record("Delete fixup: set node to BLACK");
        }
    }

public:
    ~RBTreeViz() override { destroy(root); }
    void clear() override { destroy(root); root = nullptr; frames.clear(); }

    void insertRaw(const std::string& raw) override {
        frames.clear();
        int key = 0;
        if (!parseSingleInt(raw, key)) { record("Enter a valid integer"); return; }
        Node* z = new Node(nextId++, key);
        Node *y = nullptr, *x = root;
        while (x) {
            y = x;
            if (key < x->key) x = x->left;
            else if (key > x->key) x = x->right;
            else { delete z; record("Key " + std::to_string(key) + " already exists"); return; }
        }
        z->parent = y;
        if (!y) root = z;
        else if (key < y->key) y->left = z;
        else y->right = z;
        record("RB Insert " + std::to_string(key) + " (RED)");
        insertFixup(z);
    }

    void deleteRaw(const std::string& raw) override {
        frames.clear();
        int key = 0;
        if (!parseSingleInt(raw, key)) { record("Enter a valid integer"); return; }
        Node* z = root;
        while (z && z->key != key) z = (key < z->key) ? z->left : z->right;
        if (!z) { record("Key " + std::to_string(key) + " not found"); return; }

        Node* y = z;
        Color yOrig = y->color;
        Node *x = nullptr, *xParent = nullptr;
        bool xIsLeft = false;

        if (!z->left) {
            x = z->right; xParent = z->parent;
            xIsLeft = (z->parent && z == z->parent->left);
            transplant(z, z->right);
            record("Deleted " + std::to_string(key));
        } else if (!z->right) {
            x = z->left; xParent = z->parent;
            xIsLeft = (z->parent && z == z->parent->left);
            transplant(z, z->left);
            record("Deleted " + std::to_string(key));
        } else {
            y = z->right;
            while (y->left) y = y->left;
            yOrig = y->color;
            x = y->right;
            if (y->parent == z) { xParent = y; xIsLeft = false; }
            else {
                xParent = y->parent;
                xIsLeft = (y->parent && y == y->parent->left);
                transplant(y, y->right);
                y->right = z->right;
                if (y->right) y->right->parent = y;
            }
            transplant(z, y);
            y->left = z->left;
            if (y->left) y->left->parent = y;
            y->color = z->color;
            record("Replaced " + std::to_string(key) + " with successor " + std::to_string(y->key));
        }
        delete z;
        if (yOrig == Color::BLACK) deleteFixup(x, xParent, xIsLeft);
        if (root && root->color != Color::BLACK) { root->color = Color::BLACK; record("Ensured root is BLACK"); }
    }
};

// ============================================================================
// 2. AVL TREE (Height-Balanced BST)
// ============================================================================
class AVLTreeViz : public ITreeVisualizer {
    struct Node {
        int id, key, height = 1;
        Node *left = nullptr, *right = nullptr;
        Node(int i, int k) : id(i), key(k) {}
    };
    Node* root = nullptr;
    int nextId = 1;

    void destroy(Node* n) { if (!n) return; destroy(n->left); destroy(n->right); delete n; }
    static int h(Node* n) { return n ? n->height : 0; }
    static int bf(Node* n) { return n ? h(n->left) - h(n->right) : 0; }
    static void upd(Node* n) { if (n) n->height = 1 + std::max(h(n->left), h(n->right)); }

    int collect(Node* n, int pid, int depth, int idx, std::vector<VisNode>& out) {
        if (!n) return idx;
        idx = collect(n->left, n->id, depth + 1, idx, out);
        int b = bf(n);
        std::string col = (std::abs(b) > 1) ? "#ef4444" : "#0d9488";
        out.push_back({n->id, pid, std::to_string(n->key),
                       "bf:" + std::to_string(b), col, depth, static_cast<double>(idx++)});
        return collect(n->right, n->id, depth + 1, idx, out);
    }

    void record(const std::string& act) {
        Frame f{act, {}};
        collect(root, -1, 0, 0, f.nodes);
        frames.push_back(std::move(f));
    }

    Node* rightRotate(Node* y) {
        Node* x = y->left;
        Node* T2 = x->right;
        x->right = y;
        y->left = T2;
        upd(y);
        upd(x);
        return x;
    }

    Node* leftRotate(Node* x) {
        Node* y = x->right;
        Node* T2 = y->left;
        y->left = x;
        x->right = T2;
        upd(x);
        upd(y);
        return y;
    }

    Node* insertRec(Node* node, int key, bool& inserted) {
        if (!node) { inserted = true; return new Node(nextId++, key); }
        if (key < node->key) node->left = insertRec(node->left, key, inserted);
        else if (key > node->key) node->right = insertRec(node->right, key, inserted);
        else return node;

        upd(node);
        int balance = bf(node);

        if (balance > 1 && key < node->left->key) {
            record("AVL LL imbalance at " + std::to_string(node->key) + " -> Right Rotate");
            return rightRotate(node);
        }
        if (balance < -1 && key > node->right->key) {
            record("AVL RR imbalance at " + std::to_string(node->key) + " -> Left Rotate");
            return leftRotate(node);
        }
        if (balance > 1 && key > node->left->key) {
            record("AVL LR imbalance at " + std::to_string(node->key) + " -> Left-Right Rotate");
            node->left = leftRotate(node->left);
            return rightRotate(node);
        }
        if (balance < -1 && key < node->right->key) {
            record("AVL RL imbalance at " + std::to_string(node->key) + " -> Right-Left Rotate");
            node->right = rightRotate(node->right);
            return leftRotate(node);
        }
        return node;
    }

    Node* deleteRec(Node* node, int key, bool& deleted) {
        if (!node) return nullptr;
        if (key < node->key) node->left = deleteRec(node->left, key, deleted);
        else if (key > node->key) node->right = deleteRec(node->right, key, deleted);
        else {
            deleted = true;
            if (!node->left || !node->right) {
                Node* temp = node->left ? node->left : node->right;
                delete node;
                return temp;
            }
            Node* temp = node->right;
            while (temp->left) temp = temp->left;
            node->key = temp->key;
            bool dummy = false;
            node->right = deleteRec(node->right, temp->key, dummy);
        }
        upd(node);
        int balance = bf(node);

        if (balance > 1 && bf(node->left) >= 0) {
            record("AVL Delete LL fix at " + std::to_string(node->key));
            return rightRotate(node);
        }
        if (balance > 1 && bf(node->left) < 0) {
            record("AVL Delete LR fix at " + std::to_string(node->key));
            node->left = leftRotate(node->left);
            return rightRotate(node);
        }
        if (balance < -1 && bf(node->right) <= 0) {
            record("AVL Delete RR fix at " + std::to_string(node->key));
            return leftRotate(node);
        }
        if (balance < -1 && bf(node->right) > 0) {
            record("AVL Delete RL fix at " + std::to_string(node->key));
            node->right = rightRotate(node->right);
            return leftRotate(node);
        }
        return node;
    }

public:
    ~AVLTreeViz() override { destroy(root); }
    void clear() override { destroy(root); root = nullptr; frames.clear(); }

    void insertRaw(const std::string& raw) override {
        frames.clear();
        int key = 0;
        if (!parseSingleInt(raw, key)) { record("Enter a valid integer"); return; }
        bool ins = false;
        root = insertRec(root, key, ins);
        record(ins ? ("AVL Balanced after inserting " + std::to_string(key))
                   : ("Key " + std::to_string(key) + " already exists"));
    }

    void deleteRaw(const std::string& raw) override {
        frames.clear();
        int key = 0;
        if (!parseSingleInt(raw, key)) { record("Enter a valid integer"); return; }
        bool del = false;
        root = deleteRec(root, key, del);
        record(del ? ("AVL Balanced after deleting " + std::to_string(key))
                   : ("Key " + std::to_string(key) + " not found"));
    }
};

// ============================================================================
// 3. INTERVAL TREE (Augmented Red-Black Tree storing [low, high] + maxHigh)
// ============================================================================
class IntervalTreeViz : public ITreeVisualizer {
    enum class Color { RED, BLACK };
    struct Node {
        int id, lo, hi, maxHi;
        Color color = Color::RED;
        Node *left = nullptr, *right = nullptr, *parent = nullptr;
        Node(int i, int l, int h) : id(i), lo(l), hi(h), maxHi(h) {}
    };
    Node* root = nullptr;
    int nextId = 1;

    void destroy(Node* n) { if (!n) return; destroy(n->left); destroy(n->right); delete n; }
    static bool isRed(Node* n) { return n && n->color == Color::RED; }

    void updateMax(Node* n) {
        if (!n) return;
        n->maxHi = n->hi;
        if (n->left) n->maxHi = std::max(n->maxHi, n->left->maxHi);
        if (n->right) n->maxHi = std::max(n->maxHi, n->right->maxHi);
    }

    void updateMaxUpwards(Node* n) {
        while (n) { updateMax(n); n = n->parent; }
    }

    int collect(Node* n, int depth, int idx, std::vector<VisNode>& out) {
        if (!n) return idx;
        idx = collect(n->left, depth + 1, idx, out);
        int pid = n->parent ? n->parent->id : -1;
        std::string lbl = "[" + std::to_string(n->lo) + "," + std::to_string(n->hi) + "]";
        std::string sub = "max:" + std::to_string(n->maxHi);
        std::string col = (n->color == Color::RED) ? "#ef4444" : "#1e293b";
        out.push_back({n->id, pid, lbl, sub, col, depth, static_cast<double>(idx++)});
        return collect(n->right, depth + 1, idx, out);
    }

    void record(const std::string& act) {
        Frame f{act, {}};
        collect(root, 0, 0, f.nodes);
        frames.push_back(std::move(f));
    }

    void rotateLeft(Node* x) {
        Node* y = x->right;
        if (!y) return;
        x->right = y->left;
        if (y->left) y->left->parent = x;
        y->parent = x->parent;
        if (!x->parent) root = y;
        else if (x == x->parent->left) x->parent->left = y;
        else x->parent->right = y;
        y->left = x;
        x->parent = y;
        updateMax(x);
        updateMax(y);
        record("Interval Left Rotate around [" + std::to_string(x->lo) + "," + std::to_string(x->hi) + "]");
    }

    void rotateRight(Node* y) {
        Node* x = y->left;
        if (!x) return;
        y->left = x->right;
        if (x->right) x->right->parent = y;
        x->parent = y->parent;
        if (!y->parent) root = x;
        else if (y == y->parent->right) y->parent->right = x;
        else y->parent->left = x;
        x->right = y;
        y->parent = x;
        updateMax(y);
        updateMax(x);
        record("Interval Right Rotate around [" + std::to_string(y->lo) + "," + std::to_string(y->hi) + "]");
    }

    void insertFixup(Node* z) {
        while (z->parent && z->parent->color == Color::RED) {
            Node* gp = z->parent->parent;
            if (!gp) break;
            if (z->parent == gp->left) {
                Node* u = gp->right;
                if (isRed(u)) {
                    z->parent->color = Color::BLACK; u->color = Color::BLACK; gp->color = Color::RED;
                    z = gp;
                    record("Interval Recolor parent/uncle/grandparent");
                } else {
                    if (z == z->parent->right) { z = z->parent; rotateLeft(z); }
                    z->parent->color = Color::BLACK; gp->color = Color::RED;
                    rotateRight(gp);
                }
            } else {
                Node* u = gp->left;
                if (isRed(u)) {
                    z->parent->color = Color::BLACK; u->color = Color::BLACK; gp->color = Color::RED;
                    z = gp;
                    record("Interval Recolor parent/uncle/grandparent");
                } else {
                    if (z == z->parent->left) { z = z->parent; rotateRight(z); }
                    z->parent->color = Color::BLACK; gp->color = Color::RED;
                    rotateLeft(gp);
                }
            }
        }
        if (root && root->color != Color::BLACK) { root->color = Color::BLACK; record("Set root to BLACK"); }
    }

    void transplant(Node* u, Node* v) {
        if (!u->parent) root = v;
        else if (u == u->parent->left) u->parent->left = v;
        else u->parent->right = v;
        if (v) v->parent = u->parent;
    }

public:
    ~IntervalTreeViz() override { destroy(root); }
    void clear() override { destroy(root); root = nullptr; frames.clear(); }

    void insertRaw(const std::string& raw) override {
        frames.clear();
        int lo = 0, hi = 0;
        if (!parseInterval(raw, lo, hi)) { record("Enter low-high (e.g. 10-25) or number"); return; }

        Node* z = new Node(nextId++, lo, hi);
        Node *y = nullptr, *x = root;
        while (x) {
            y = x;
            if (lo < x->lo || (lo == x->lo && hi < x->hi)) x = x->left;
            else if (lo > x->lo || (lo == x->lo && hi > x->hi)) x = x->right;
            else { delete z; record("Interval [" + std::to_string(lo) + "," + std::to_string(hi) + "] exists"); return; }
        }
        z->parent = y;
        if (!y) root = z;
        else if (lo < y->lo || (lo == y->lo && hi < y->hi)) y->left = z;
        else y->right = z;

        updateMaxUpwards(z);
        record("Inserted [" + std::to_string(lo) + "," + std::to_string(hi) + "]");
        insertFixup(z);
        updateMaxUpwards(z);
    }

    void deleteRaw(const std::string& raw) override {
        frames.clear();
        int lo = 0, hi = 0;
        if (!parseInterval(raw, lo, hi)) { record("Enter low-high or low endpoint to delete"); return; }

        bool hasDash = (raw.find('-', (raw.size() > 0 && raw[0] == '-') ? 1 : 0) != std::string::npos) ||
                       (raw.find(',') != std::string::npos);

        Node* z = root;
        while (z) {
            if (hasDash && z->lo == lo && z->hi == hi) break;
            if (!hasDash && z->lo == lo) break;
            if (lo < z->lo || (hasDash && lo == z->lo && hi < z->hi)) z = z->left;
            else z = z->right;
        }
        if (!z) { record("Interval not found"); return; }

        std::string removedLabel = "[" + std::to_string(z->lo) + "," + std::to_string(z->hi) + "]";
        Node* fixStart = z->parent;

        if (!z->left) {
            transplant(z, z->right);
        } else if (!z->right) {
            transplant(z, z->left);
        } else {
            Node* y = z->right;
            while (y->left) y = y->left;
            fixStart = (y->parent == z) ? y : y->parent;
            if (y->parent != z) {
                transplant(y, y->right);
                y->right = z->right;
                if (y->right) y->right->parent = y;
            }
            transplant(z, y);
            y->left = z->left;
            if (y->left) y->left->parent = y;
            y->color = z->color;
            updateMax(y);
        }
        delete z;
        updateMaxUpwards(fixStart);
        if (root) root->color = Color::BLACK;
        record("Deleted interval " + removedLabel + " & updated max endpoints");
    }
};

// ============================================================================
// 4. SEGMENT TREE (Range-Sum Tree over Dynamic Array)
// ============================================================================
class SegmentTreeViz : public ITreeVisualizer {
    std::vector<int> arr;

    void buildNodes(int nodeIdx, int pid, int l, int r, int depth, double x, double spread,
                    std::vector<int>& seg, std::vector<VisNode>& out) {
        if (l == r) {
            seg[nodeIdx] = arr[l];
            out.push_back({nodeIdx, pid, std::to_string(seg[nodeIdx]),
                           "[" + std::to_string(l) + "]", "#7c3aed", depth, x});
            return;
        }
        int mid = (l + r) / 2;
        buildNodes(nodeIdx * 2, nodeIdx, l, mid, depth + 1, x - spread, spread * 0.5, seg, out);
        buildNodes(nodeIdx * 2 + 1, nodeIdx, mid + 1, r, depth + 1, x + spread, spread * 0.5, seg, out);
        seg[nodeIdx] = seg[nodeIdx * 2] + seg[nodeIdx * 2 + 1];
        out.push_back({nodeIdx, pid, std::to_string(seg[nodeIdx]),
                       "[" + std::to_string(l) + ".." + std::to_string(r) + "]", "#4f46e5", depth, x});
    }

    void recordSnapshot(const std::string& act) {
        Frame f{act, {}};
        if (!arr.empty()) {
            int n = static_cast<int>(arr.size());
            std::vector<int> seg(4 * n + 4, 0);
            double initialSpread = std::max(1.0, static_cast<double>(n) * 0.45);
            buildNodes(1, -1, 0, n - 1, 0, initialSpread * 2.0, initialSpread, seg, f.nodes);
            std::sort(f.nodes.begin(), f.nodes.end(),
                      [](const VisNode& a, const VisNode& b) { return a.x < b.x; });
        }
        frames.push_back(std::move(f));
    }

public:
    void clear() override { arr.clear(); frames.clear(); }

    void insertRaw(const std::string& raw) override {
        frames.clear();
        int val = 0;
        if (!parseSingleInt(raw, val)) { recordSnapshot("Enter an integer value"); return; }
        arr.push_back(val);
        recordSnapshot("Appended " + std::to_string(val) + " at index " +
                       std::to_string(arr.size() - 1) + " & rebuilt range sums");
    }

    void deleteRaw(const std::string& raw) override {
        frames.clear();
        int val = 0;
        if (!parseSingleInt(raw, val)) { recordSnapshot("Enter value to remove from array"); return; }
        auto it = std::find(arr.begin(), arr.end(), val);
        if (it == arr.end()) {
            recordSnapshot("Value " + std::to_string(val) + " not in segment array");
            return;
        }
        arr.erase(it);
        recordSnapshot("Removed " + std::to_string(val) + " & rebuilt Segment Tree");
    }
};

// ============================================================================
// 5. FIBONACCI / BINOMIAL HEAP TREE (Min-Heap Forest with Degree Consolidation)
// ============================================================================
class FibonacciTreeViz : public ITreeVisualizer {
    struct Node {
        int id, key, degree = 0;
        std::vector<Node*> children;
        Node(int i, int k) : id(i), key(k) {}
    };
    std::vector<Node*> roots;
    int nextId = 1;

    void destroy(Node* n) {
        if (!n) return;
        for (Node* c : n->children) destroy(c);
        delete n;
    }

    double collectSubtree(Node* n, int pid, int depth, double xCursor, std::vector<VisNode>& out) {
        if (n->children.empty()) {
            std::string col = (pid == -1) ? "#d97706" : "#0284c7";
            out.push_back({n->id, pid, std::to_string(n->key),
                           "deg:" + std::to_string(n->degree), col, depth, xCursor});
            return xCursor + 1.0;
        }
        double startX = xCursor;
        for (Node* c : n->children) {
            xCursor = collectSubtree(c, n->id, depth + 1, xCursor, out);
        }
        double midX = (startX + (xCursor - 1.0)) * 0.5;
        std::string col = (pid == -1) ? "#d97706" : "#0284c7";
        out.push_back({n->id, pid, std::to_string(n->key),
                       "deg:" + std::to_string(n->degree), col, depth, midX});
        return xCursor;
    }

    void record(const std::string& act) {
        Frame f{act, {}};
        double cursor = 0.0;
        for (Node* r : roots) {
            cursor = collectSubtree(r, -1, 0, cursor, f.nodes) + 0.6;
        }
        std::sort(f.nodes.begin(), f.nodes.end(),
                  [](const VisNode& a, const VisNode& b) { return a.x < b.x; });
        frames.push_back(std::move(f));
    }

    void consolidate() {
        std::vector<Node*> degTable(32, nullptr);
        std::vector<Node*> work = roots;
        roots.clear();

        for (Node* w : work) {
            Node* x = w;
            int d = x->degree;
            while (d < static_cast<int>(degTable.size()) && degTable[d] != nullptr) {
                Node* y = degTable[d];
                if (x->key > y->key) std::swap(x, y);
                x->children.push_back(y);
                x->degree++;
                degTable[d] = nullptr;
                d++;
            }
            if (d >= static_cast<int>(degTable.size())) degTable.resize(d + 2, nullptr);
            degTable[d] = x;
        }

        for (Node* t : degTable) {
            if (t) roots.push_back(t);
        }
        record("Consolidated trees of equal degree (Binomial/Fibonacci link)");
    }

    bool removeKeyRec(Node* parent, int key) {
        for (size_t i = 0; i < parent->children.size(); ++i) {
            Node* c = parent->children[i];
            if (c->key == key) {
                parent->children.erase(parent->children.begin() + i);
                parent->degree = static_cast<int>(parent->children.size());
                for (Node* grand : c->children) roots.push_back(grand);
                delete c;
                return true;
            }
            if (removeKeyRec(c, key)) return true;
        }
        return false;
    }

public:
    ~FibonacciTreeViz() override { for (Node* r : roots) destroy(r); }
    void clear() override { for (Node* r : roots) destroy(r); roots.clear(); frames.clear(); }

    void insertRaw(const std::string& raw) override {
        frames.clear();
        int val = 0;
        if (!parseSingleInt(raw, val)) { record("Enter an integer value"); return; }
        roots.push_back(new Node(nextId++, val));
        record("Added degree-0 tree (" + std::to_string(val) + ") to root list");
    }

    void deleteRaw(const std::string& raw) override {
        frames.clear();
        if (roots.empty()) { record("Heap forest is empty"); return; }

        int val = 0;
        bool hasVal = parseSingleInt(raw, val);

        // If user leaves box blank or enters current min root, perform Extract-Min + Consolidate
        auto minIt = std::min_element(roots.begin(), roots.end(),
                                      [](Node* a, Node* b) { return a->key < b->key; });

        if (!hasVal || (*minIt)->key == val) {
            Node* minNode = *minIt;
            int removedKey = minNode->key;
            roots.erase(minIt);
            for (Node* c : minNode->children) roots.push_back(c);
            delete minNode;
            record("Extracted min root " + std::to_string(removedKey) + " & promoted children");
            if (!roots.empty()) consolidate();
            return;
        }

        // Otherwise search root list and subtrees for the requested key
        for (size_t i = 0; i < roots.size(); ++i) {
            if (roots[i]->key == val) {
                Node* target = roots[i];
                roots.erase(roots.begin() + i);
                for (Node* c : target->children) roots.push_back(c);
                delete target;
                record("Removed root " + std::to_string(val) + " & promoted children");
                if (!roots.empty()) consolidate();
                return;
            }
            if (removeKeyRec(roots[i], val)) {
                record("Cut & deleted " + std::to_string(val) + " (promoted children to root list)");
                consolidate();
                return;
            }
        }
        record("Key " + std::to_string(val) + " not found");
    }
};