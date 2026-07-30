#ifndef BTREE_H
#define BTREE_H

#include <vector>
#include <algorithm>
#include <cstdint>


template <typename K, typename V, int MIN_DEGREE = 64>
class BTree {
private:
    struct Node {
        bool leaf;
        std::vector<K> keys;
        std::vector<V> values;
        std::vector<Node*> children;

        Node(bool isLeaf) : leaf(isLeaf) {}
    };

    Node* root;
    const int t = MIN_DEGREE;
    size_t count = 0;

    // Search within a node (returns true + value if found)
    bool searchNode(Node* node, const K& key, V& outValue) const {
        int i = 0;
        while (i < (int)node->keys.size() && key > node->keys[i]) i++;

        if (i < (int)node->keys.size() && node->keys[i] == key) {
            outValue = node->values[i];
            return true;
        }
        if (node->leaf) return false;
        return searchNode(node->children[i], key, outValue);
    }

    void splitChild(Node* parent, int idx) {
        Node* fullChild = parent->children[idx];
        Node* newChild = new Node(fullChild->leaf);

        int mid = t - 1; // index of median key

        // Right half of keys/values go to newChild
        newChild->keys.assign(fullChild->keys.begin() + mid + 1, fullChild->keys.end());
        newChild->values.assign(fullChild->values.begin() + mid + 1, fullChild->values.end());

        if (!fullChild->leaf) {
            newChild->children.assign(fullChild->children.begin() + mid + 1, fullChild->children.end());
            fullChild->children.resize(mid + 1);
        }

        K medianKey = fullChild->keys[mid];
        V medianValue = fullChild->values[mid];

        fullChild->keys.resize(mid);
        fullChild->values.resize(mid);

        parent->children.insert(parent->children.begin() + idx + 1, newChild);
        parent->keys.insert(parent->keys.begin() + idx, medianKey);
        parent->values.insert(parent->values.begin() + idx, medianValue);
    }

    void insertNonFull(Node* node, const K& key, const V& value) {
        int i = (int)node->keys.size() - 1;

        if (node->leaf) {
            node->keys.push_back(key);
            node->values.push_back(value);
            while (i >= 0 && node->keys[i] > key) {
                node->keys[i + 1] = node->keys[i];
                node->values[i + 1] = node->values[i];
                i--;
            }
            node->keys[i + 1] = key;
            node->values[i + 1] = value;
        } else {
            while (i >= 0 && node->keys[i] > key) i--;
            i++;
            if ((int)node->children[i]->keys.size() == 2 * t - 1) {
                splitChild(node, i);
                if (key > node->keys[i]) i++;
            }
            insertNonFull(node->children[i], key, value);
        }
    }

    void destroy(Node* node) {
        if (!node) return;
        if (!node->leaf) {
            for (auto c : node->children) destroy(c);
        }
        delete node;
    }

public:
    BTree() {
        root = new Node(true);
    }

    ~BTree() {
        destroy(root);
    }

    void insert(const K& key, const V& value) {
        count++;
        if ((int)root->keys.size() == 2 * t - 1) {
            Node* newRoot = new Node(false);
            newRoot->children.push_back(root);
            root = newRoot;
            splitChild(root, 0);
            insertNonFull(root, key, value);
        } else {
            insertNonFull(root, key, value);
        }
    }

    bool search(const K& key, V& outValue) const {
        return searchNode(root, key, outValue);
    }

    size_t size() const { return count; }
};

#endif
