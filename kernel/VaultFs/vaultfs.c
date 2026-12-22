#include <stdint.h>
#include <stddef.h>
#include "../memory/pmm.h"
#include "../memory/kmalloc.h"
#include "vaultfs.h"
#include "string.h"

#define VAULT_MAX_DEPTH 64
#define VAULT_PATH_MAX  256

static VaultProfile *get_profile(VaultFs *fs, uint64_t profile_id) {
    for (uint8_t i = 0; i < fs->profile_count; i++)
        if (fs->profiles[i].profile_id == profile_id)
            return &fs->profiles[i];
    return NULL;
}

static void node_free(VaultNode *node) {
    if (node->data != NULL)
        pmm_free_pages_contig(virt_to_phys((uint64_t)node->data), node->data_pages);
    kfree(node);
}

static void index_push(VaultIndex *idx, VaultNode *node) {
    node->next = idx->head;
    idx->head  = node;
    idx->count++;
}

static int index_remove(VaultIndex *idx, VaultNode *node) {
    VaultNode *prev = NULL;
    for (VaultNode *n = idx->head; n; prev = n, n = n->next) {
        if (n != node) continue;
        if (prev) prev->next = n->next;
        else      idx->head  = n->next;
        idx->count--;
        n->next = NULL;
        return 0;
    }
    return -1;
}

static int index_contains(VaultIndex *idx, VaultNode *node) {
    for (VaultNode *n = idx->head; n; n = n->next)
        if (n == node) return 1;
    return 0;
}

static VaultNode *find_child(VaultIndex *idx, uint64_t parent, const char *name) {
    for (VaultNode *n = idx->head; n; n = n->next)
        if (n->inode_id != n->parent_inode && n->parent_inode == parent && strcmp(n->name, name) == 0)
            return n;
    return NULL;
}

static VaultNode *lookup_child(VaultFs *fs, VaultProfile *p, uint64_t parent, const char *name) {
    VaultNode *n = p ? find_child(&p->layer2, parent, name) : NULL;
    if (n) return n->type == VAULT_DELETED ? NULL : n;
    n = find_child(&fs->layer1, parent, name);
    if (n) return n;
    return find_child(&fs->layer0, parent, name);
}

static int layer_of(VaultFs *fs, VaultProfile *p, VaultNode *node) {
    if (index_contains(&fs->layer0, node)) return 0;
    if (index_contains(&fs->layer1, node)) return 1;
    if (p && index_contains(&p->layer2, node)) return 2;
    return -1;
}

static int valid_name(const char *name) {
    if (name[0] == '\0') return 0;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
    int len = 0;
    for (const char *c = name; *c; c++, len++)
        if (*c == '/') return 0;
    return len <= VAULT_NAME_MAX;
}

static int has_children_in(VaultIndex *idx, uint64_t inode) {
    for (VaultNode *n = idx->head; n; n = n->next)
        if (n->inode_id != inode && n->parent_inode == inode && n->type != VAULT_DELETED)
            return 1;
    return 0;
}

static int dir_has_children(VaultFs *fs, VaultProfile *only, uint64_t inode) {
    if (has_children_in(&fs->layer0, inode)) return 1;
    if (has_children_in(&fs->layer1, inode)) return 1;
    if (only) return has_children_in(&only->layer2, inode);
    for (uint8_t i = 0; i < fs->profile_count; i++)
        if (has_children_in(&fs->profiles[i].layer2, inode)) return 1;
    return 0;
}

static int dir_is_cwd(VaultFs *fs, uint64_t inode) {
    for (uint8_t i = 0; i < fs->profile_count; i++)
        if (fs->profiles[i].cwd_inode == inode) return 1;
    return 0;
}

static void purge_tombstones(VaultFs *fs, uint64_t parent) {
    for (uint8_t i = 0; i < fs->profile_count; i++) {
        VaultIndex *idx = &fs->profiles[i].layer2;
        VaultNode *n = idx->head;
        while (n) {
            VaultNode *next = n->next;
            if (n->type == VAULT_DELETED && n->parent_inode == parent) {
                index_remove(idx, n);
                node_free(n);
            }
            n = next;
        }
    }
}

static void make_tombstone(VaultNode *node) {
    if (node->data != NULL)
        pmm_free_pages_contig(virt_to_phys((uint64_t)node->data), node->data_pages);
    node->type       = VAULT_DELETED;
    node->data       = NULL;
    node->size       = 0;
    node->data_pages = 0;
}

void vaultfs_init(VaultFs *fs) {
    memset(fs, 0, sizeof(VaultFs));
    fs->next_inode = 1;

    VaultNode *root = kmalloc(sizeof(VaultNode));
    if (root == NULL) return;

    root->inode_id     = 0;
    root->parent_inode = 0;
    root->type         = VAULT_DIR;
    root->name[0]      = '/';
    root->name[1]      = '\0';
    root->next         = NULL;

    fs->layer0.head  = root;
    fs->layer0.count = 1;
}

VaultNode *vaultfs_resolve_inode(VaultFs *fs, uint64_t profile_id, uint64_t inode_id) {
    VaultProfile *p = get_profile(fs, profile_id);
    if (p) {
        for (VaultNode *n = p->layer2.head; n; n = n->next) {
            if (n->inode_id == inode_id)
                return n->type == VAULT_DELETED ? NULL : n;
        }
    }

    for (VaultNode *n = fs->layer1.head; n; n = n->next)
        if (n->inode_id == inode_id) return n;

    for (VaultNode *n = fs->layer0.head; n; n = n->next)
        if (n->inode_id == inode_id) return n;

    return NULL;
}

VaultNode *vaultfs_resolve_path(VaultFs *fs, uint64_t profile_id, const char *path) {
    VaultProfile *p = get_profile(fs, profile_id);
    uint64_t current = 0;

    if (path[0] != '/' && p != NULL)
        current = p->cwd_inode;

    char segment[VAULT_NAME_MAX + 1];
    const char *s = path;

    for (;;) {
        while (*s == '/') s++;
        if (*s == '\0') break;

        int len = 0;
        while (*s != '/' && *s != '\0') {
            if (len >= VAULT_NAME_MAX) return NULL;
            segment[len++] = *s++;
        }
        segment[len] = '\0';

        if (strcmp(segment, ".") == 0) continue;

        VaultNode *dir = vaultfs_resolve_inode(fs, profile_id, current);
        if (dir == NULL || dir->type != VAULT_DIR) return NULL;

        if (strcmp(segment, "..") == 0) {
            current = dir->parent_inode;
            continue;
        }

        VaultNode *found = lookup_child(fs, p, current, segment);
        if (found == NULL) return NULL;
        current = found->inode_id;
    }

    return vaultfs_resolve_inode(fs, profile_id, current);
}

static int split_parent(VaultFs *fs, uint64_t profile_id, const char *path, uint64_t *parent_out, char *name_out) {
    char buf[VAULT_PATH_MAX];
    if (strlcpy(buf, path, sizeof(buf)) >= sizeof(buf)) return -1;

    int len = strlen(buf);
    while (len > 1 && buf[len - 1] == '/')
        buf[--len] = '\0';

    char *slash = NULL;
    for (int i = 0; i < len; i++)
        if (buf[i] == '/') slash = &buf[i];

    const char *name;
    VaultNode *dir;
    if (slash == NULL) {
        name = buf;
        dir  = vaultfs_resolve_path(fs, profile_id, "");
    } else {
        *slash = '\0';
        name = slash + 1;
        dir  = vaultfs_resolve_path(fs, profile_id, buf[0] ? buf : "/");
    }

    if (dir == NULL || dir->type != VAULT_DIR) return -1;
    if (!valid_name(name)) return -1;

    strlcpy(name_out, name, VAULT_NAME_MAX + 1);
    *parent_out = dir->inode_id;
    return 0;
}

const uint8_t *vaultfs_read(VaultFs *fs, uint64_t profile_id, const char *path, uint64_t *size_out) {
    VaultNode *node = vaultfs_resolve_path(fs, profile_id, path);
    if (node == NULL || node->type != VAULT_FILE) return NULL;
    if (node->data == NULL) return NULL;
    *size_out = node->size;
    return node->data;
}

VaultNode *vaultfs_create(VaultFs *fs, uint64_t profile_id, const char *name, uint64_t parent_inode, VaultNodeType type) {
    VaultProfile *p = get_profile(fs, profile_id);
    if (p == NULL || !valid_name(name)) return NULL;

    VaultNode *node = find_child(&p->layer2, parent_inode, name);
    if (node != NULL) {
        if (node->type != VAULT_DELETED) return NULL;
        node->inode_id         = fs->next_inode++;
        node->type             = type;
        node->owner_profile_id = profile_id;
        return node;
    }

    node = kmalloc(sizeof(VaultNode));
    if (node == NULL) return NULL;

    node->inode_id         = fs->next_inode++;
    node->parent_inode     = parent_inode;
    node->type             = type;
    node->data             = NULL;
    node->size             = 0;
    node->data_pages       = 0;
    node->owner_profile_id = profile_id;
    strlcpy(node->name, name, sizeof(node->name));

    index_push(&p->layer2, node);
    return node;
}

int vaultfs_write(VaultFs *fs, uint64_t profile_id, const char *path, const uint8_t *data, uint64_t size) {
    VaultProfile *p = get_profile(fs, profile_id);
    if (p == NULL) return -1;

    uint64_t pages_needed = (size + PAGE_SIZE - 1) / PAGE_SIZE;
    if (pages_needed == 0) pages_needed = 1;

    uint64_t phys = pmm_alloc_pages_contig(pages_needed);
    if (phys == 0) return -1;
    uint8_t *buf = (uint8_t *)phys_to_virt(phys);
    memcpy(buf, data, size);

    VaultNode *target = vaultfs_resolve_path(fs, profile_id, path);
    if (target != NULL) {
        int layer = layer_of(fs, p, target);
        if (target->type != VAULT_FILE || layer <= 0) goto fail;
        if (layer == 1 && target->owner_profile_id != profile_id) {
            target = vaultfs_create(fs, profile_id, target->name, target->parent_inode, VAULT_FILE);
            if (target == NULL) goto fail;
        }
    } else {
        uint64_t parent;
        char name[VAULT_NAME_MAX + 1];
        if (split_parent(fs, profile_id, path, &parent, name) != 0) goto fail;
        target = vaultfs_create(fs, profile_id, name, parent, VAULT_FILE);
        if (target == NULL) goto fail;
    }

    if (target->data != NULL)
        pmm_free_pages_contig(virt_to_phys((uint64_t)target->data), target->data_pages);

    target->data       = buf;
    target->size       = size;
    target->data_pages = pages_needed;
    return 0;

fail:
    pmm_free_pages_contig(phys, pages_needed);
    return -1;
}

int vaultfs_mkdir(VaultFs *fs, uint64_t profile_id, const char *path) {
    if (vaultfs_resolve_path(fs, profile_id, path) != NULL) return -1;

    uint64_t parent;
    char name[VAULT_NAME_MAX + 1];
    if (split_parent(fs, profile_id, path, &parent, name) != 0) return -1;

    return vaultfs_create(fs, profile_id, name, parent, VAULT_DIR) ? 0 : -1;
}

int vaultfs_delete(VaultFs *fs, uint64_t profile_id, const char *path) {
    VaultProfile *p = get_profile(fs, profile_id);
    if (p == NULL) return -1;

    VaultNode *node = vaultfs_resolve_path(fs, profile_id, path);
    if (node == NULL || node->inode_id == 0) return -1;

    int layer = layer_of(fs, p, node);
    int owned = (layer == 2) || (layer == 1 && node->owner_profile_id == profile_id);

    if (node->type == VAULT_DIR) {
        if (dir_has_children(fs, owned ? NULL : p, node->inode_id)) return -1;
        if (dir_is_cwd(fs, node->inode_id)) return -1;
    }

    if (layer == 2) {
        if (find_child(&fs->layer1, node->parent_inode, node->name) ||
            find_child(&fs->layer0, node->parent_inode, node->name)) {
            make_tombstone(node);
            return 0;
        }
        if (node->type == VAULT_DIR) purge_tombstones(fs, node->inode_id);
        index_remove(&p->layer2, node);
        node_free(node);
        return 0;
    }

    if (layer == 1 && owned) {
        if (node->type == VAULT_DIR) purge_tombstones(fs, node->inode_id);
        index_remove(&fs->layer1, node);
        node_free(node);
        return 0;
    }

    if (layer == 0 || layer == 1)
        return vaultfs_create(fs, profile_id, node->name, node->parent_inode, VAULT_DELETED) ? 0 : -1;

    return -1;
}

int vaultfs_publish(VaultFs *fs, uint64_t profile_id, const char *path) {
    VaultProfile *p = get_profile(fs, profile_id);
    if (p == NULL) return -1;

    VaultNode *node = vaultfs_resolve_path(fs, profile_id, path);
    if (node == NULL || layer_of(fs, p, node) != 2) return -1;
    if (find_child(&fs->layer1, node->parent_inode, node->name)) return -1;

    VaultNode *chain[VAULT_MAX_DEPTH];
    int depth = 0;
    uint64_t cur = node->parent_inode;
    while (cur != 0) {
        VaultNode *dir = NULL;
        for (VaultNode *n = p->layer2.head; n; n = n->next) {
            if (n->inode_id == cur && n->type != VAULT_DELETED) { dir = n; break; }
        }
        if (dir == NULL) break;
        if (dir->type != VAULT_DIR || depth >= VAULT_MAX_DEPTH) return -1;
        if (find_child(&fs->layer1, dir->parent_inode, dir->name)) return -1;
        chain[depth++] = dir;
        cur = dir->parent_inode;
    }

    for (int i = depth - 1; i >= 0; i--) {
        index_remove(&p->layer2, chain[i]);
        chain[i]->owner_profile_id = profile_id;
        index_push(&fs->layer1, chain[i]);
    }

    index_remove(&p->layer2, node);
    node->owner_profile_id = profile_id;
    index_push(&fs->layer1, node);
    return 0;
}

int vaultfs_depublish(VaultFs *fs, uint64_t profile_id, const char *path) {
    VaultProfile *p = get_profile(fs, profile_id);
    if (p == NULL) return -1;

    VaultNode *node = vaultfs_resolve_path(fs, profile_id, path);
    if (node == NULL || layer_of(fs, p, node) != 1) return -1;
    if (node->owner_profile_id != profile_id) return -1;

    if (node->type == VAULT_DIR) {
        if (has_children_in(&fs->layer1, node->inode_id)) return -1;
        for (uint8_t i = 0; i < fs->profile_count; i++) {
            if (&fs->profiles[i] == p) continue;
            if (has_children_in(&fs->profiles[i].layer2, node->inode_id)) return -1;
            if (fs->profiles[i].cwd_inode == node->inode_id) return -1;
        }
    }

    index_remove(&fs->layer1, node);
    index_push(&p->layer2, node);

    uint64_t cur = node->parent_inode;
    while (cur != 0) {
        VaultNode *dir = NULL;
        for (VaultNode *n = fs->layer1.head; n; n = n->next) {
            if (n->inode_id == cur) { dir = n; break; }
        }
        if (dir == NULL || dir->type != VAULT_DIR || dir->owner_profile_id != profile_id) break;
        if (has_children_in(&fs->layer1, dir->inode_id)) break;
        int used = 0;
        for (uint8_t i = 0; i < fs->profile_count; i++) {
            if (&fs->profiles[i] == p) continue;
            if (has_children_in(&fs->profiles[i].layer2, dir->inode_id) || fs->profiles[i].cwd_inode == dir->inode_id) {
                used = 1;
                break;
            }
        }
        if (used) break;
        index_remove(&fs->layer1, dir);
        index_push(&p->layer2, dir);
        cur = dir->parent_inode;
    }
    return 0;
}

int vaultfs_create_profile(VaultFs *fs, uint64_t profile_id, const char *name) {
    if (fs->profile_count >= 16) return -1;
    if (name[0] == '\0') return -1;
    if (get_profile(fs, profile_id) != NULL) return -1;
    if (vaultfs_find_profile_by_name(fs, name) != NULL) return -1;

    VaultProfile *p = &fs->profiles[fs->profile_count];
    p->profile_id   = profile_id;
    p->layer2.count = 0;
    p->layer2.head  = NULL;
    p->cwd_inode    = 0;
    strlcpy(p->name, name, sizeof(p->name));
    fs->profile_count++;
    return 0;
}

int vault_destroy_profile(VaultFs *fs, uint64_t profile_id) {
    for (uint8_t i = 0; i < fs->profile_count; i++) {
        if (fs->profiles[i].profile_id != profile_id) continue;

        VaultNode *curr = fs->profiles[i].layer2.head;
        while (curr) {
            VaultNode *next = curr->next;
            node_free(curr);
            curr = next;
        }

        VaultNode *prev = NULL;
        curr = fs->layer1.head;
        while (curr) {
            VaultNode *next = curr->next;
            if (curr->owner_profile_id == profile_id) {
                if (prev) prev->next = next;
                else      fs->layer1.head = next;
                node_free(curr);
                fs->layer1.count--;
            } else {
                prev = curr;
            }
            curr = next;
        }

        fs->profile_count--;
        fs->profiles[i] = fs->profiles[fs->profile_count];

        for (uint8_t j = 0; j < fs->profile_count; j++) {
            VaultProfile *other = &fs->profiles[j];
            if (vaultfs_resolve_inode(fs, other->profile_id, other->cwd_inode) == NULL)
                other->cwd_inode = 0;
        }

        return 0;
    }

    return -1;
}

VaultProfile *vaultfs_find_profile_by_name(VaultFs *fs, const char *name) {
    for (uint8_t i = 0; i < fs->profile_count; i++) {
        if (strcmp(fs->profiles[i].name, name) == 0)
            return &fs->profiles[i];
    }
    return NULL;
}

int vaultfs_cd(VaultFs *fs, uint64_t profile_id, const char *path) {
    VaultProfile *p = get_profile(fs, profile_id);
    if (p == NULL) return -1;

    VaultNode *node = vaultfs_resolve_path(fs, profile_id, path);
    if (node == NULL || node->type != VAULT_DIR) return -1;

    p->cwd_inode = node->inode_id;
    return 0;
}

void vaultfs_get_cwd_path(VaultFs *fs, uint64_t profile_id, char *out, uint64_t max) {
    if (max < 2) {
        if (max == 1) out[0] = '\0';
        return;
    }

    VaultProfile *p = get_profile(fs, profile_id);
    uint64_t cwd = p ? p->cwd_inode : 0;

    if (cwd != 0 && vaultfs_resolve_inode(fs, profile_id, cwd) == NULL) {
        p->cwd_inode = 0;
        cwd = 0;
    }

    if (cwd == 0) {
        out[0] = '/';
        out[1] = '\0';
        return;
    }

    uint64_t total = 0;
    uint64_t current = cwd;
    for (int depth = 0; current != 0 && depth < VAULT_MAX_DEPTH; depth++) {
        VaultNode *node = vaultfs_resolve_inode(fs, profile_id, current);
        if (node == NULL) break;
        total += 1 + strlen(node->name);
        current = node->parent_inode;
    }

    uint64_t pos = total < max - 1 ? total : max - 1;
    out[pos] = '\0';

    current = cwd;
    for (int depth = 0; current != 0 && depth < VAULT_MAX_DEPTH && pos > 0; depth++) {
        VaultNode *node = vaultfs_resolve_inode(fs, profile_id, current);
        if (node == NULL) break;
        int len = strlen(node->name);
        for (int k = len - 1; k >= 0 && pos > 0; k--)
            out[--pos] = node->name[k];
        if (pos > 0) out[--pos] = '/';
        current = node->parent_inode;
    }

    if (total >= max && max > 4) {
        out[0] = '.';
        out[1] = '.';
        out[2] = '.';
    }
}

int vaultfs_list(VaultFs *fs, uint64_t profile_id, vault_list_cb cb, void *ctx) {
    VaultProfile *p = get_profile(fs, profile_id);
    if (p == NULL) return -1;
    uint64_t cwd = p->cwd_inode;

    for (VaultNode *n = p->layer2.head; n; n = n->next)
        if (n->parent_inode == cwd && n->inode_id != cwd && n->type != VAULT_DELETED)
            cb(n, ctx);

    for (VaultNode *n = fs->layer1.head; n; n = n->next) {
        if (n->parent_inode != cwd || n->inode_id == cwd) continue;
        if (find_child(&p->layer2, cwd, n->name)) continue;
        cb(n, ctx);
    }

    for (VaultNode *n = fs->layer0.head; n; n = n->next) {
        if (n->parent_inode != cwd || n->inode_id == cwd) continue;
        if (find_child(&p->layer2, cwd, n->name)) continue;
        if (find_child(&fs->layer1, cwd, n->name)) continue;
        cb(n, ctx);
    }

    return 0;
}
