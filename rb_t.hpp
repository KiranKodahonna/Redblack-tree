#pragma once
#include <sstream>
#include <string>
#include <vector>

enum class Color { RED, BLACK };

struct Node {
    int key;
    Color color = Color::RED;
    Node *left = nullptr, *right = nullptr, *parent = nullptr;
    explicit Node(int k) : key(k) {}
};

struct VisNode {
    int key;
    int parentKey; // -1 if root
    bool isRed;
    int depth;
    int xIndex;
    bool highlighted;
};

struct Frame {
    std::string action;
    std::vector<VisNode> nodes;
};

class RBTree {
public:
    Node* root = nullptr;
    std::vector<Frame> frames;

    ~RBTree() {
        destroyTree(root);
    }

    void clear() {
        destroyTree(root);
        root = nullptr;
        frames.clear();
    }

    Node* search(int key) {
        frames.clear();

        Node* current = root;
        while (current) {
            if (current->key == key) {
                record("Found key " + std::to_string(key), current);
                return current;
            }

            record("Checking node " + std::to_string(current->key) +
                   " while searching for " + std::to_string(key), current);
            current = (key < current->key) ? current->left : current->right;
        }

        record("Key " + std::to_string(key) + " not found");
        return nullptr;
    }

    void insert(int key) {
        frames.clear();

        Node* z = new Node(key);
        Node* y = nullptr;
        Node* x = root;

        while (x != nullptr) {
            y = x;
            if (z->key < x->key) {
                x = x->left;
            } else if (z->key > x->key) {
                x = x->right;
            } else {
                delete z;
                record("Key " + std::to_string(key) + " already exists (skipped)");
                return;
            }
        }

        z->parent = y;
        if (y == nullptr) {
            root = z;
        } else if (z->key < y->key) {
            y->left = z;
        } else {
            y->right = z;
        }

        record("Inserted " + std::to_string(key) + " (RED)");
        insertFixup(z);
    }

    void erase(int key) {
        frames.clear();

        Node* z = findNode(root, key);
        if (!z) {
            record("Key " + std::to_string(key) + " not found");
            return;
        }

        Node* y = z;
        Color yOriginalColor = y->color;
        Node* x = nullptr;
        Node* xParent = nullptr;
        bool xIsLeft = false;

        if (!z->left) {
            x = z->right;
            xParent = z->parent;
            xIsLeft = (z->parent && z == z->parent->left);
            transplant(z, z->right);
            record("Removed " + std::to_string(key) + " (had no left child)");
        } else if (!z->right) {
            x = z->left;
            xParent = z->parent;
            xIsLeft = (z->parent && z == z->parent->left);
            transplant(z, z->left);
            record("Removed " + std::to_string(key) + " (had no right child)");
        } else {
            y = minimum(z->right);
            yOriginalColor = y->color;
            x = y->right;

            if (y->parent == z) {
                xParent = y;
                xIsLeft = false; // y is in z->right, so y->right is a right child
            } else {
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

            record("Replaced " + std::to_string(key) + " with inorder successor " +
                   std::to_string(y->key));
        }

        delete z;

        if (yOriginalColor == Color::BLACK) {
            deleteFixup(x, xParent, xIsLeft);
        }

        if (root && root->color != Color::BLACK) {
            root->color = Color::BLACK;
            record("Ensured root is BLACK");
        }
    }

    std::string framesToJson() const {
        std::ostringstream out;
        out << "[";
        for (size_t i = 0; i < frames.size(); ++i) {
            if (i > 0) out << ",";
            out << "{\"action\":\"" << escapeJson(frames[i].action) << "\",\"nodes\":[";
            for (size_t j = 0; j < frames[i].nodes.size(); ++j) {
                const auto& n = frames[i].nodes[j];
                if (j > 0) out << ",";
                out << "{\"key\":" << n.key
                    << ",\"parent\":" << n.parentKey
                    << ",\"red\":" << (n.isRed ? "true" : "false")
                    << ",\"depth\":" << n.depth
                    << ",\"x\":" << n.xIndex
                    << ",\"highlighted\":" << (n.highlighted ? "true" : "false") << "}";
            }
            out << "]}";
        }
        out << "]";
        return out.str();
    }

private:
    static std::string escapeJson(const std::string& s) {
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

    void destroyTree(Node* n) {
        if (!n) return;
        destroyTree(n->left);
        destroyTree(n->right);
        delete n;
    }

    Node* findNode(Node* n, int key) const {
        while (n && n->key != key) {
            n = (key < n->key) ? n->left : n->right;
        }
        return n;
    }

    Node* minimum(Node* n) const {
        while (n && n->left) n = n->left;
        return n;
    }

    static bool isRed(Node* n) {
        return n != nullptr && n->color == Color::RED;
    }

    void transplant(Node* u, Node* v) {
        if (!u->parent) {
            root = v;
        } else if (u == u->parent->left) {
            u->parent->left = v;
        } else {
            u->parent->right = v;
        }
        if (v) {
            v->parent = u->parent;
        }
    }

    int collect(Node* n, int depth, int idx, std::vector<VisNode>& out,
                Node* highlightedNode) {
        if (!n) return idx;
        idx = collect(n->left, depth + 1, idx, out, highlightedNode);
        int pKey = n->parent ? n->parent->key : -1;
        out.push_back({n->key, pKey, n->color == Color::RED, depth, idx++,
                       n == highlightedNode});
        return collect(n->right, depth + 1, idx, out, highlightedNode);
    }

    void record(const std::string& action, Node* highlightedNode = nullptr) {
        Frame f;
        f.action = action;
        collect(root, 0, 0, f.nodes, highlightedNode);
        frames.push_back(f);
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
                    if (z == z->parent->right) {
                        z = z->parent;
                        rotateLeft(z);
                    }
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
                    if (z == z->parent->left) {
                        z = z->parent;
                        rotateRight(z);
                    }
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

    void deleteFixup(Node* x, Node* parent, bool xIsLeft) {
        while (x != root && !isRed(x) && parent != nullptr) {
            if (xIsLeft) {
                Node* w = parent->right; // sibling
                if (isRed(w)) {
                    w->color = Color::BLACK;
                    parent->color = Color::RED;
                    rotateLeft(parent);
                    w = parent->right;
                    record("Delete fixup: red sibling -> left rotation");
                }
                if (!w) {
                    x = parent;
                    xIsLeft = (parent->parent && parent == parent->parent->left);
                    parent = parent->parent;
                    continue;
                }
                if (!isRed(w->left) && !isRed(w->right)) {
                    w->color = Color::RED;
                    x = parent;
                    xIsLeft = (parent->parent && parent == parent->parent->left);
                    parent = parent->parent;
                    record("Delete fixup: black sibling with black children -> recolor sibling RED");
                } else {
                    if (!isRed(w->right)) {
                        if (w->left) w->left->color = Color::BLACK;
                        w->color = Color::RED;
                        rotateRight(w);
                        w = parent->right;
                        record("Delete fixup: near nephew RED -> right rotation on sibling");
                    }
                    if (w) {
                        w->color = parent->color;
                        if (w->right) w->right->color = Color::BLACK;
                    }
                    parent->color = Color::BLACK;
                    rotateLeft(parent);
                    record("Delete fixup: far nephew RED -> left rotation on parent");
                    x = root;
                    break;
                }
            } else {
                Node* w = parent->left; // sibling
                if (isRed(w)) {
                    w->color = Color::BLACK;
                    parent->color = Color::RED;
                    rotateRight(parent);
                    w = parent->left;
                    record("Delete fixup: red sibling -> right rotation");
                }
                if (!w) {
                    x = parent;
                    xIsLeft = (parent->parent && parent == parent->parent->left);
                    parent = parent->parent;
                    continue;
                }
                if (!isRed(w->right) && !isRed(w->left)) {
                    w->color = Color::RED;
                    x = parent;
                    xIsLeft = (parent->parent && parent == parent->parent->left);
                    parent = parent->parent;
                    record("Delete fixup: black sibling with black children -> recolor sibling RED");
                } else {
                    if (!isRed(w->left)) {
                        if (w->right) w->right->color = Color::BLACK;
                        w->color = Color::RED;
                        rotateLeft(w);
                        w = parent->left;
                        record("Delete fixup: near nephew RED -> left rotation on sibling");
                    }
                    if (w) {
                        w->color = parent->color;
                        if (w->left) w->left->color = Color::BLACK;
                    }
                    parent->color = Color::BLACK;
                    rotateRight(parent);
                    record("Delete fixup: far nephew RED -> right rotation on parent");
                    x = root;
                    break;
                }
            }
        }

        if (x) {
            x->color = Color::BLACK;
            record("Delete fixup: set fixup node to BLACK");
        }
    }
};