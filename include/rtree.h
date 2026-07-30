#ifndef RTREE_H
#define RTREE_H

#include <vector>
#include <algorithm>
#include <limits>
#include <cstdint>


template <typename V, int MAX_ENTRIES = 8>
class RTree {
public:
    struct Rect {
        double minX, minY, maxX, maxY;

        static Rect fromPoint(double x, double y) {
            return Rect{x, y, x, y};
        }

        double area() const {
            return (maxX - minX) * (maxY - minY);
        }

        bool contains(const Rect& o) const {
            return minX <= o.minX && minY <= o.minY && maxX >= o.maxX && maxY >= o.maxY;
        }

        bool intersects(const Rect& o) const {
            return !(o.minX > maxX || o.maxX < minX || o.minY > maxY || o.maxY < minY);
        }

        Rect combine(const Rect& o) const {
            return Rect{
                std::min(minX, o.minX), std::min(minY, o.minY),
                std::max(maxX, o.maxX), std::max(maxY, o.maxY)
            };
        }

        double enlargement(const Rect& o) const {
            Rect combined = combine(o);
            return combined.area() - area();
        }
    };

private:
    struct Node {
        bool leaf;
        std::vector<Rect> rects;         // bounding rect for each child/entry
        std::vector<Node*> children;     // used if !leaf
        std::vector<V> values;           // used if leaf
        Node* parent = nullptr;

        Node(bool isLeaf) : leaf(isLeaf) {}
    };

    Node* root;
    size_t count = 0;

    Rect boundingRectOf(Node* node) const {
        Rect r = node->rects[0];
        for (size_t i = 1; i < node->rects.size(); i++) r = r.combine(node->rects[i]);
        return r;
    }

    // Pick the child whose bounding rect needs the least enlargement to
    // include the new rect (ties broken by smaller area).
    int chooseSubtree(Node* node, const Rect& r) const {
        int best = 0;
        double bestEnlargement = std::numeric_limits<double>::max();
        double bestArea = std::numeric_limits<double>::max();
        for (size_t i = 0; i < node->rects.size(); i++) {
            double enl = node->rects[i].enlargement(r);
            double area = node->rects[i].area();
            if (enl < bestEnlargement || (enl == bestEnlargement && area < bestArea)) {
                bestEnlargement = enl;
                bestArea = area;
                best = (int)i;
            }
        }
        return best;
    }

    // Guttman's linear-time split: pick two seeds far apart, then
    // distribute remaining entries to whichever group needs less enlargement.
    template <typename T>
    void linearSplit(std::vector<Rect>& rects, std::vector<T>& items,
                      std::vector<Rect>& outRectsA, std::vector<T>& outItemsA,
                      std::vector<Rect>& outRectsB, std::vector<T>& outItemsB) {
        size_t n = rects.size();
        // Find seeds: pair with largest separation (normalized) - simplified linear pick
        int seedA = 0, seedB = 1;
        double worst = -std::numeric_limits<double>::max();
        for (size_t i = 0; i < n; i++) {
            for (size_t j = i + 1; j < n; j++) {
                Rect combined = rects[i].combine(rects[j]);
                double separation = combined.area() - rects[i].area() - rects[j].area();
                if (separation > worst) {
                    worst = separation;
                    seedA = (int)i;
                    seedB = (int)j;
                }
            }
        }

        outRectsA.push_back(rects[seedA]);
        outItemsA.push_back(items[seedA]);
        outRectsB.push_back(rects[seedB]);
        outItemsB.push_back(items[seedB]);

        Rect boundA = rects[seedA];
        Rect boundB = rects[seedB];

        for (size_t i = 0; i < n; i++) {
            if ((int)i == seedA || (int)i == seedB) continue;
            double enlA = boundA.enlargement(rects[i]);
            double enlB = boundB.enlargement(rects[i]);
            if (enlA < enlB) {
                outRectsA.push_back(rects[i]);
                outItemsA.push_back(items[i]);
                boundA = boundA.combine(rects[i]);
            } else {
                outRectsB.push_back(rects[i]);
                outItemsB.push_back(items[i]);
                boundB = boundB.combine(rects[i]);
            }
        }
    }

    void adjustParent(Node* node) {
        while (node->parent != nullptr) {
            Node* parent = node->parent;
            for (size_t i = 0; i < parent->children.size(); i++) {
                if (parent->children[i] == node) {
                    parent->rects[i] = boundingRectOf(node);
                    break;
                }
            }
            node = parent;
        }
    }

    void insertLeaf(Node* leaf, const Rect& r, const V& value) {
        leaf->rects.push_back(r);
        leaf->values.push_back(value);

        if (leaf->rects.size() > MAX_ENTRIES) {
            splitNode(leaf);
        } else {
            adjustParent(leaf);
        }
    }

    void splitNode(Node* node) {
        std::vector<Rect> rectsA, rectsB;

        if (node->leaf) {
            std::vector<V> valuesA, valuesB;
            linearSplit(node->rects, node->values, rectsA, valuesA, rectsB, valuesB);

            node->rects = rectsA;
            node->values = valuesA;

            Node* sibling = new Node(true);
            sibling->rects = rectsB;
            sibling->values = valuesB;
            attachSplitSibling(node, sibling);
        } else {
            std::vector<Node*> childrenA, childrenB;
            linearSplit(node->rects, node->children, rectsA, childrenA, rectsB, childrenB);

            node->rects = rectsA;
            node->children = childrenA;
            for (auto c : node->children) c->parent = node;

            Node* sibling = new Node(false);
            sibling->rects = rectsB;
            sibling->children = childrenB;
            for (auto c : sibling->children) c->parent = sibling;
            attachSplitSibling(node, sibling);
        }
    }

    void attachSplitSibling(Node* node, Node* sibling) {
        if (node->parent == nullptr) {
            // Splitting the root: create a new root
            Node* newRoot = new Node(false);
            newRoot->rects.push_back(boundingRectOf(node));
            newRoot->children.push_back(node);
            newRoot->rects.push_back(boundingRectOf(sibling));
            newRoot->children.push_back(sibling);
            node->parent = newRoot;
            sibling->parent = newRoot;
            root = newRoot;
        } else {
            Node* parent = node->parent;
            sibling->parent = parent;
            for (size_t i = 0; i < parent->children.size(); i++) {
                if (parent->children[i] == node) {
                    parent->rects[i] = boundingRectOf(node);
                    break;
                }
            }
            parent->rects.push_back(boundingRectOf(sibling));
            parent->children.push_back(sibling);

            if (parent->children.size() > MAX_ENTRIES) {
                splitNode(parent);
            } else {
                adjustParent(parent);
            }
        }
    }

    bool searchNode(Node* node, const Rect& r, V& outValue) const {
        if (node->leaf) {
            for (size_t i = 0; i < node->rects.size(); i++) {
                if (node->rects[i].minX == r.minX && node->rects[i].minY == r.minY &&
                    node->rects[i].maxX == r.maxX && node->rects[i].maxY == r.maxY) {
                    outValue = node->values[i];
                    return true;
                }
            }
            return false;
        }
        for (size_t i = 0; i < node->rects.size(); i++) {
            if (node->rects[i].intersects(r)) {
                if (searchNode(node->children[i], r, outValue)) return true;
            }
        }
        return false;
    }

    void destroy(Node* node) {
        if (!node) return;
        if (!node->leaf) {
            for (auto c : node->children) destroy(c);
        }
        delete node;
    }

public:
    RTree() {
        root = new Node(true);
    }

    ~RTree() {
        destroy(root);
    }

    void insert(double x, double y, const V& value) {
        Rect r = Rect::fromPoint(x, y);
        Node* node = root;
        while (!node->leaf) {
            int idx = chooseSubtree(node, r);
            node = node->children[idx];
        }
        insertLeaf(node, r, value);
        count++;
    }

    // Exact point search (x, y)
    bool search(double x, double y, V& outValue) const {
        Rect r = Rect::fromPoint(x, y);
        return searchNode(root, r, outValue);
    }

    size_t size() const { return count; }
};

#endif // RTREE_H
