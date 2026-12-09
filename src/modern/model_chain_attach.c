/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "event_orient.h"

/* 80135cdc: nine rotation halfwords and three translation words; pad kept. */
static void copy_transform(const TransformObject *source, MATRIX *out)
{
    out->m[0][0] = source->local_m00; out->m[0][1] = source->local_m01;
    out->m[0][2] = source->local_m02; out->m[1][0] = source->local_m10;
    out->m[1][1] = source->local_m11; out->m[1][2] = source->local_m12;
    out->m[2][0] = source->local_m20; out->m[2][1] = source->local_m21;
    out->m[2][2] = source->local_m22;
    out->t[0] = source->local_tx; out->t[1] = source->local_ty;
    out->t[2] = source->local_tz;
}

static void attach_child(ShipRaceSlot *child, ObjectHeader *model, TransformObject *parent,
                         ShipRaceSlot *root, ShipRaceSlot *sibling, Gte *gte)
{
    child->model = model;
    model->transform->parent = parent;
    child->parent = root;
    child->sibling = sibling;
    child->child = NULL;
    copy_transform(model->transform, &child->world);
    child->world.t[0] = (int32_t)((uint32_t)child->world.t[0] + (uint32_t)root->world.t[0]);
    child->world.t[1] = (int32_t)((uint32_t)child->world.t[1] - (uint32_t)root->world.t[1]);
    child->world.t[2] = (int32_t)((uint32_t)child->world.t[2] - (uint32_t)root->world.t[2]);
    ship_event_rotate(gte, &child->local, 0, 0, 0);
    child->local.t[0] = child->local.t[1] = child->local.t[2] = 0;
}

void ship_model_chain_attach(int16_t index, TransformObject *parent,
                             ShipRaceSlot *slots, ObjectHeader *const *models, Gte *gte)
{
    const int16_t second = (int16_t)(index + 1), third = (int16_t)(index + 2);
    ShipRaceSlot *root = &slots[index];
    root->model = models[index];
    root->model->transform->parent = parent;
    root->parent = NULL;
    root->sibling = NULL;
    root->child = &slots[second];
    copy_transform(root->model->transform, &root->world);
    attach_child(&slots[second], models[second], parent, root, &slots[third], gte);
    attach_child(&slots[third], models[third], parent, root, NULL, gte);
}
