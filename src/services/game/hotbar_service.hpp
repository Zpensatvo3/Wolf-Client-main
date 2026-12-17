#pragma once

#include "../../mappings.hpp"

class cache;

namespace services::hotbar
{
    bool valid_slot(int slot);
    int selected_slot(const maps::PlayerInventory& inventory);

    // Updates only the client-side selected slot so Minecraft's own tick loop
    // sends UpdateSelectedSlotC2SPacket in vanilla pre-movement packet order.
    bool select_local(maps::PlayerInventory inventory, int slot);

    // Changes the local selection and immediately uses Minecraft's own slot
    // synchronizer so client and server state remain in the same transaction.
    bool select(maps::PlayerInventory inventory,
        const maps::ClientPlayerInteractionManager& manager, int slot);
    bool select(const maps::ClientPlayerEntity& player,
        const maps::ClientPlayerInteractionManager& manager, int slot);
    bool select(::cache& cache, int slot);

    // Restores only while the module still owns the selected slot. A manual
    // player slot change therefore never gets overwritten by delayed cleanup.
    bool restore_if_owned(const maps::ClientPlayerEntity& player,
        const maps::ClientPlayerInteractionManager& manager,
        int previous_slot, int owned_slot);
}
