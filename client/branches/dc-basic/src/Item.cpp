// Item.cpp — merged from Item_ChaosMix.cpp, Item_ClickHandler.cpp, Item_Display.cpp, Item_Durability.cpp, Item_Equip.cpp, Item_EquipmentAutoSwap.cpp, Item_EquipmentQueries.cpp, Item_EquipSlots.cpp, Item_Inventory.cpp, Item_InventoryGrid.cpp, Item_InventoryRender.cpp, Item_LegacyGridInsert.cpp, Item_LegacyHelpers.cpp, Item_LegacyLinker.cpp, Item_Move.cpp, Item_ServerValue.cpp, Item_SpecialOption.cpp, Item_TypeLegacy.cpp, ItemDrop_Render.cpp, ItemDrop_Render2.cpp.

#include "stdafx.h"
#include "ContentCatalog.h"
#include "globals.h"
#include "functions.h"
#include <cstdint>
#include "ITimer.h"
#include "IInput.h"
#include "ItemDefines.h"
#include "Item_ServerValue.h"
#include "RightClickMove.h"
#include "ChaosMixRates.h"
#include "structs.h"
#include "Net.h"
#include "PlatformHeaders.h"
#include "Gfx.h"
#include "Text.h"
#include "Item_Equip.h"
#include "ChatListBox.h"
#include "TextCore.h"
#include "Party.h"
#include "EntityName.h"
#include "NetText.h"
#include "TerrainDraw.h"
#include "BufferedDraw.h"
#include "RenderFxSnapshots.h"
#include "ObjectBounds.h"
#include "ISocket.h"
#include "UserSettings.h"
#include "MapManager.h"
#include "structs.h"        // ITEM, ITEM_ATTRIBUTE
#include "MaterialVisuals.h"
#include <vector>
#include <climits>
#include "GameServerProtocol.h"
#include "ItemDrop_Render.h"

// Item_ChaosMix.cpp
//
// Validación de recetas del chaos mix y su helper del panel de inventario.


// CheckMixRecipe @ 0x004E40F0
// Validates chaos/mix recipe ingredients in the mix inventory grid.
// Scans all items, counts by category (wings, jewels, excellent items, +level items).
// Sets ItemAttrMaxHeight (max height), ItemAttrMaxWidth (max width).
#if 0
int __cdecl CheckMixRecipe(short* param_1, int param_2, int param_3) {
    // 0x004E40F0 — Validates chaos/mix recipe ingredients in the mix inventory grid.
    // param_1 = inventory array base (short*, stride 0x22 words = 0x44 bytes)
    // param_2 = grid width, param_3 = grid height
    // Scans all items, counts by category, then matches known recipes.
    // Returns recipe ID (1..11) or 0 (invalid) or negative (level mismatch).

    // Category counters (local_78[0..18] in Ghidra = 19 ints)
    int counters[19];
    memset(counters, 0, sizeof(counters));
    // counters[0] = totalItems (local_78[0])
    // counters[1] = jewelOfChaos count (local_78[1])  — item 0x18F (399)
    // counters[2] = excellentItemCount (local_78[2])
    // counters[3] = devilSquareKey count (local_78[3]) — item 0x1D1 (473)

    // Named counters mapped from Ghidra locals:
    int& totalItems     = counters[0];   // local_78[0]
    int& jewelOfChaos   = counters[1];   // local_78[1]  — type 0x18F
    int& excellentItems = counters[2];   // local_78[2]
    int& dsKeyA         = counters[3];   // local_78[3]  — type 0x1D1

    int blessCount     = 0;  // local_64 — level 9 jewels
    int soulCount      = 0;  // local_60 — level 10 jewels
    int creationCount  = 0;  // local_5c — type 0x1CD
    int creationCount2 = 0;  // local_58 — type 0x1CE
    int normalCount    = 0;  // local_50 — items that aren't excellent
    int gemstoneCount  = 0;  // local_4c — type 0x1D6
    int luckCharmCount = 0;  // local_48 — type 0x1AE
    int wingCount      = 0;  // local_44 — type 0x180..0x182
    int excellentArmor = 0;  // local_40 — excellent items with level > 3
    int excellentSpecial = 0;// local_3c — (not set in decompile, stays 0)
    int ringOfXformA   = 0;  // local_38 — excellent items that are 0x46/0x86/0xA7
    int featherCount   = 0;  // local_34 — type 0x1B0
    int clawCount      = 0;  // local_30 — type 0x1B1
    int cipherCount    = 0;  // local_54 — type 0x1A2

    unsigned int levelB0 = 0;  // local_10 — level of type 0x1B0
    unsigned int levelB1 = 0;  // local_c  — level of type 0x1B1
    unsigned int levelD1 = 0;  // local_1c — level of type 0x1D1
    unsigned int levelD2 = 0;  // local_18 — level of type 0x1D2
    int dsKeyB         = 0;  // local_68 — type 0x1D2
    int totalValue     = 0;  // local_28 — accumulated item value for wing recipe
    int wingValue      = 0;  // local_24 — wing base value

    ItemAttrMaxHeight = 1;  // max height
    ItemAttrMaxWidth = 1;  // max width

    unsigned int itemLevel = 0;
    int strideBytes = param_2 * 0x44;

    if (param_3 <= 0) goto done_scan;

    {
        short* rowBase = param_1;
        int rowsLeft = param_3;
        do {
            short* psVar12 = rowBase;
            int colsLeft = param_2;
            if (param_2 > 0) {
                do {
                    short sVar2 = *psVar12;
                    if (sVar2 != -1 && *(int*)(psVar12 + 0x1C) > 0) {
                        int iVar5 = (int)sVar2;
                        totalItems++;

                        // Update max dimensions
                        uintptr_t attrBase = iVar5 * 0x40 + ItemAttributeBase;
                        if (ItemAttrMaxWidth <= (int)(unsigned int)*(unsigned char*)(attrBase + 0x20)) {
                            ItemAttrMaxWidth = (int)(unsigned int)*(unsigned char*)(attrBase + 0x20);
                        }
                        if ((int)ItemAttrMaxHeight <= (int)(unsigned int)*(unsigned char*)(attrBase + 0x21)) {
                            ItemAttrMaxHeight = (int)(unsigned int)*(unsigned char*)(attrBase + 0x21);
                        }

                        itemLevel = *(int*)(psVar12 + 2) >> 3 & 0xF;
                        bool bVar4 = false;
                        bool hasSocket = false;

                        // Check if item is a jewel (type < 0x180 or type in 0x180..0x186)
                        if (sVar2 < 0x180 || sVar2 < 0x187) {
                            if (itemLevel == 9) {
                                blessCount++;
                            } else if (itemLevel == 10) {
                                soulCount++;
                            } else {
                                goto check_type;
                            }
                            MixSocketFlag = 0;
                            bVar4 = true;
                            hasSocket = true;
                        }

                    check_type:
                        if ((unsigned int)(iVar5 - 0x180) > 0x56) {
                            // Not a special item (types outside 0x180..0x1D6 range)
                            goto check_default;
                        }

                        switch (iVar5) {
                        case 0x180: case 0x181: case 0x182:
                            // Wings
                            wingCount++;
                            WingMixFlagBits = 0;
                            wingValue = ItemValue((ITEM*)psVar12, 0);
                            {
                                unsigned int socketCount = (unsigned int)*(unsigned char*)(psVar12 + 0x12);
                                int si = 0;
                                if (socketCount != 0) {
                                    do {
                                        unsigned char bVal = *(unsigned char*)((int)psVar12 + si + 0x25);
                                        if (bVal > 0x3B) {
                                            if (bVal < 0x3E) {
                                                WingMixFlagBits = (unsigned int)*(unsigned char*)((int)psVar12 + si + 0x2D);
                                            } else if (bVal == 0x41) {
                                                WingMixFlagBits = (unsigned int)*(unsigned char*)((int)psVar12 + si + 0x2D) << 2;
                                            }
                                        }
                                        si++;
                                    } while (si < (int)socketCount);
                                }
                            }
                            goto scan_socket_flag;

                        case 0x18F:  // 399 — Jewel of Chaos
                            jewelOfChaos++;
                            break;

                        case 0x1A2:  // 418 — Cipher item (Devil Square piece?)
                            if ((char)psVar12[0x0D] == -1) {
                                cipherCount++;
                            }
                            break;

                        case 0x1AE:  // 430 — Luck Charm / Loch's Feather
                            luckCharmCount++;
                            break;

                        case 0x1B0:  // 432 — Feather of Condor
                            featherCount++;
                            levelB0 = itemLevel;
                            break;

                        case 0x1B1:  // 433 — Claw of Beast
                            clawCount++;
                            levelB1 = itemLevel;
                            break;

                        case 0x1CD:  // 461 — Jewel of Creation
                            creationCount++;
                            break;

                        case 0x1CE:  // 462 — Jewel of Creation 2
                            creationCount2++;
                            break;

                        case 0x1D1:  // 473 — Devil Square Key A
                            dsKeyA++;
                            levelD1 = itemLevel;
                            break;

                        case 0x1D2:  // 474 — Devil Square Key B
                            dsKeyB++;
                            levelD2 = itemLevel;
                            break;

                        case 0x1D6:  // 470 — Gemstone
                            gemstoneCount++;
                            break;

                        default:
                        check_default:
                            {
                                // Check for excellent items (option bytes 0x3C..0x3F)
                                bool foundExcellent = false;
                                if (sVar2 < 0x180 && itemLevel > 3) {
                                    MixSocketFlag = 0;
                                    bVar4 = true;
                                    hasSocket = true;
                                }
                                unsigned int socketCount2 = (unsigned int)*(unsigned char*)(psVar12 + 0x12);
                                if (socketCount2 != 0) {
                                    for (int si2 = 0; si2 < (int)socketCount2; si2++) {
                                        unsigned char bVal2 = *(unsigned char*)((int)psVar12 + si2 + 0x25);
                                        if (bVal2 > 0x3B && bVal2 < 0x40 && !foundExcellent) {
                                            excellentItems++;
                                            if (sVar2 == 0x46 || sVar2 == 0x86 || sVar2 == 0xA7) {
                                                ringOfXformA++;
                                            }
                                            foundExcellent = true;
                                        }
                                    }
                                    if (!foundExcellent) goto count_normal;
                                } else {
                                count_normal:
                                    normalCount++;
                                }
                                // Check excellent armor with level > 3
                                if ((*(unsigned char*)((int)psVar12 + 0x1B) & 0x3F) != 0 && itemLevel > 3) {
                                    excellentArmor++;
                                    int val = ItemValue((ITEM*)psVar12, 0);
                                    totalValue += val;
                                }
                            }
                            goto scan_socket_flag_end;
                        }

                    scan_socket_flag:
                        // Scan for socket flag '@' (0x40) in option bytes
                        {
                            unsigned int sc = (unsigned int)*(unsigned char*)(psVar12 + 0x12);
                            if (sc != 0) {
                                for (int si3 = 0; si3 < (int)sc; si3++) {
                                    if (*(char*)((int)psVar12 + si3 + 0x25) == 0x40) {
                                        WingMixFlagBits = 1;  // WingMixFlag for wing path
                                        if (hasSocket) {
                                            MixSocketFlag = 1;
                                        }
                                    }
                                }
                            }
                        }
                    scan_socket_flag_end:
                        ;
                    }
                    colsLeft--;
                    psVar12 += 0x22;  // stride 0x44 bytes
                } while (colsLeft != 0);
            }
            rowBase = (short*)((int)rowBase + strideBytes);
            rowsLeft--;
        } while (rowsLeft != 0);
    }

done_scan:
    // Recipe matching logic
    if (totalItems == 3) {
        if (jewelOfChaos == 1) {
            // 3 items + 1 chaos jewel
            if (dsKeyA == 1 && dsKeyB == 1) {
                // Devil Square key recipe
                if (levelD1 == levelD2) {
                    MixRecipeLevel = levelD1 + 1;
                    return 2;
                }
                return -2;
            }
            if (featherCount == 1 && clawCount == 1) {
                // Feather + Claw recipe
                if (levelB0 == levelB1) {
                    MixRecipeLevel = levelB0 + 1;
                    return 8;
                }
                return -8;
            }
            goto check_wing_recipe;
        }
    } else {
        if (jewelOfChaos == 1) goto check_wing_recipe;
        goto check_other_recipes;
    }

    // Fall through to other recipes
    goto check_other_recipes;

check_wing_recipe:
    if (luckCharmCount == 1 && wingCount == 1 &&
        totalItems == excellentArmor + 3 && excellentSpecial == 0) {
        MixValueScore = wingValue / 4000000 + totalValue / 40000;
        if (MixValueScore > 0x59) {
            MixValueScore = 0x5A;
        }
        return 7;
    }
    goto check_other_recipes_detail;

check_other_recipes:
    ;
check_other_recipes_detail:
    if (totalItems == 4) {
        if (jewelOfChaos == 1) {
            if (blessCount == 1 && creationCount == 1 && creationCount2 == 1) {
                return 3;
            }
            goto check_final;
        }
    } else if (totalItems == 6) {
        if (jewelOfChaos == 1) {
            if (soulCount == 1 && creationCount == 2 && creationCount2 == 2) {
                return 4;
            }
            goto check_final;
        }
    } else if (totalItems == 0x0B) {
        if (cipherCount == 10 && jewelOfChaos == 1) {
            return 5;
        }
    } else if (totalItems == 2 && gemstoneCount == 1 && jewelOfChaos == 1) {
        return 6;
    }

check_final:
    if (jewelOfChaos < 1) {
        return 0;
    }

    // Check if all items are excellent (no other categories)
    if (excellentItems > 0 && dsKeyA == 0 && dsKeyB == 0 &&
        cipherCount == 0 && normalCount == 0 && gemstoneCount == 0 &&
        luckCharmCount == 0 && wingCount == 0 &&
        excellentSpecial == 0 && featherCount == 0 && clawCount == 0) {
        // Recipe 1 or 11 depending on whether ringOfXformA items present
        return (ringOfXformA < 1) ? 1 : 11;
    }
    return 0;
}

// RenderInventoryInterface @ 0x004ECBA0 (~20 lines) — renders inventory background bitmaps
// RenderBitmap(0x104, x, y, 190, 256, ...); // top half
// RenderBitmap(0x105, x, y+offset1, 190, 177, ...); // bottom half
// if (Flag) RenderBitmap(0x117, x, y+offset2, 190, 10, ...); // separator line
#endif

int __cdecl CheckMixRecipe(short* param_1, int param_2, int param_3) {
    char counts[77];
    memset(counts + 1, 0, 0x4C);


    int levelD1 = 0;
    int levelD2 = 0;
    int levelB0 = 0;
    int levelB1 = 0;
    int wingValue = 0;
    int excellentValue = 0;

    ItemAttrMaxHeight = 1;
    ItemAttrMaxWidth = 1;

    if (param_3 > 0) {
        int rowStrideBytes = 68 * param_2;
        BYTE* rowBase = reinterpret_cast<BYTE*>(param_1);

        for (int row = 0; row < param_3; ++row) {
            BYTE* itemPtr = rowBase;
            for (int col = 0; col < param_2; ++col) {
                short itemType = *(short*)itemPtr;
                if (itemType != (short)0xFFFF && *(int *)&AsItem(itemPtr)->Key > 0) {
                    ++*(int*)(counts + 1);

                    uintptr_t attrBase = ItemAttributeBase + itemType * 0x40;
                    const int kind = ItemBehaviorType(itemType);   // 0.97.20: rangos y recetas por comportamiento
                    int attrW = *(unsigned char*)(attrBase + 0x20);
                    int attrH = *(unsigned char*)(attrBase + 0x21);
                    // 004E40F0 compares directly against ITEM_ATTRIBUTE; it
                    // does not clamp these dimensions to the usual 1..8 grid.
                    if (ItemAttrMaxWidth <= attrW) ItemAttrMaxWidth = attrW;
                    if (ItemAttrMaxHeight <= attrH) ItemAttrMaxHeight = attrH;

                    int itemLevel = (AsItem(itemPtr)->Level >> 3) & 0xF;
                    char* socketFlagPtr = 0;
                    bool scanSocketFlag = false;

                    if (kind < ITEM_WING_ELF || kind <= ITEM_WING_DARKNESS) {
                        if (itemLevel == 9) {
                            ++*(int*)(counts + 21);
                            MixSocketFlag = 0;
                            scanSocketFlag = true;
                            socketFlagPtr = (char*)&MixSocketFlag;
                        } else if (itemLevel == 10) {
                            ++*(int*)(counts + 25);
                            MixSocketFlag = 0;
                            scanSocketFlag = true;
                            socketFlagPtr = (char*)&MixSocketFlag;
                        }
                    }

                    switch (kind) {
                    case ITEM_WING_ELF:
                    case ITEM_WING_HEAVEN:
                    case ITEM_WING_SATAN:
                    {
                        ++*(int*)(counts + 53);
                        WingMixFlagBits = 0;
                        wingValue = ItemValue((ITEM*)itemPtr, 0);
                        int socketCount = AsItem(itemPtr)->SpecialNum;
                        for (int i = 0; i < socketCount; ++i) {
                            unsigned char v = *(unsigned char*)(itemPtr + 37 + i);
                            if (v >= 0x3C) {
                                if (v <= 0x3D) {
                                    WingMixFlagBits = *(unsigned char*)(itemPtr + 45 + i);
                                } else if (v == 0x41) {
                                    WingMixFlagBits = 4 * *(unsigned char*)(itemPtr + 45 + i);
                                }
                            }
                        }
                        break;
                    }
                    case ITEM_JEWEL_CHAOS:
                        ++*(int*)(counts + 5);
                        break;
                    case ITEM_HELPER_UNIRIA:
                        if (AsItem(itemPtr)->Durability == 0xFF) {
                            ++*(int*)(counts + 37);
                        }
                        break;
                    case 430:
                        ++*(int*)(counts + 49);
                        break;
                    case 432:
                        levelB0 = itemLevel;
                        ++*(int*)(counts + 69);
                        break;
                    case 433:
                        levelB1 = itemLevel;
                        ++*(int*)(counts + 73);
                        break;
                    case ITEM_JEWEL_BLESS:
                        ++*(int*)(counts + 29);
                        break;
                    case ITEM_JEWEL_SOUL:
                        ++*(int*)(counts + 33);
                        break;
                    case 465:
                        levelD1 = itemLevel;
                        ++*(int*)(counts + 13);
                        break;
                    case 466:
                        levelD2 = itemLevel;
                        ++*(int*)(counts + 17);
                        break;
                    case ITEM_JEWEL_CREATION:
                        ++*(int*)(counts + 45);
                        break;
                    default:
                    {
                        bool foundExcellent = false;
                        if (kind < ITEM_WING_ELF && itemLevel >= 4) {
                            MixSocketFlag = 0;
                            scanSocketFlag = true;
                            socketFlagPtr = (char*)&MixSocketFlag;
                        }

                        int socketCount = AsItem(itemPtr)->SpecialNum;
                        for (int i = 0; i < socketCount; ++i) {
                            unsigned char v = *(unsigned char*)(itemPtr + 37 + i);
                            if (v >= 0x3C && v <= 0x3F && !foundExcellent) {
                                ++*(int*)(counts + 9);
                                if (kind == 70 || kind == 134 || kind == 167) {
                                    ++*(int*)(counts + 65);
                                }
                                foundExcellent = true;
                            }
                        }

                        if (!foundExcellent) {
                            ++*(int*)(counts + 41);
                        }

                        if ((AsItem(itemPtr)->Option1 & 0x3F) != 0 && itemLevel >= 4) {
                            ++*(int*)(counts + 57);
                            excellentValue += ItemValue((ITEM*)itemPtr, 0);
                        }
                        break;
                    }
                    }

                    if (scanSocketFlag) {
                        int socketCount = AsItem(itemPtr)->SpecialNum;
                        for (int i = 0; i < socketCount; ++i) {
                            if (*(unsigned char*)(itemPtr + 37 + i) == 0x40) {
                                WingMixFlagBits = 1;
                                if (socketFlagPtr) {
                                    *socketFlagPtr = 1;
                                }
                            }
                        }
                    }
                }

                itemPtr += 68;
            }
            rowBase += rowStrideBytes;
        }
    }

    int totalItems = *(int*)(counts + 1);
    int jewelOfChaos = *(int*)(counts + 5);

    if (totalItems == 3 && jewelOfChaos == 1) {
        if (*(int*)(counts + 13) == 1 && *(int*)(counts + 17) == 1) {
            if (levelD1 != levelD2) return -2;
            MixRecipeLevel = levelD1 + 1;
            return 2;
        }
        if (*(int*)(counts + 69) == 1 && *(int*)(counts + 73) == 1) {
            if (levelB0 != levelB1) return -8;
            MixRecipeLevel = levelB0 + 1;
            return 8;
        }
    }

    if (jewelOfChaos == 1
        && *(int*)(counts + 49) == 1
        && *(int*)(counts + 53) == 1
        && totalItems == *(int*)(counts + 57) + 3
        && !*(int*)(counts + 61)) {
        MixValueScore = wingValue / 4000000 + excellentValue / 40000;
        if (MixValueScore >= 90) MixValueScore = 90;
        return 7;
    }

    switch (totalItems) {
    case 4:
        if (jewelOfChaos == 1
            && *(int*)(counts + 21) == 1
            && *(int*)(counts + 29) == 1
            && *(int*)(counts + 33) == 1) {
            return 3;
        }
        break;
    case 6:
        if (jewelOfChaos == 1
            && *(int*)(counts + 25) == 1
            && *(int*)(counts + 29) == 2
            && *(int*)(counts + 33) == 2) {
            return 4;
        }
        break;
    case 11:
        if (*(int*)(counts + 37) == 10 && jewelOfChaos == 1) {
            return 5;
        }
        break;
    default:
        if (totalItems == 2 && *(int*)(counts + 45) == 1 && jewelOfChaos == 1) {
            return 6;
        }
        break;
    }

    if (jewelOfChaos <= 0) return 0;

    if (*(int*)(counts + 9) > 0
        && !*(int*)(counts + 13)
        && !*(int*)(counts + 17)
        && !*(int*)(counts + 37)
        && !*(int*)(counts + 41)
        && !*(int*)(counts + 45)
        && !*(int*)(counts + 49)
        && !*(int*)(counts + 53)
        && !*(int*)(counts + 61)
        && !*(int*)(counts + 69)
        && !*(int*)(counts + 73)) {
        return (*(int*)(counts + 65) <= 0) ? 1 : 11;
    }

    return 0;
}

// RenderInventoryInterface vive en Render/HUD_Pass6.cpp.

// Item_ClickHandler.cpp
//
// Port FIEL del IDA decompile `sub_4D23B0` (`004D23B0_sub_4D23B0.c`, 14783
// bytes / ~1521 líneas). Esta es la función central de **interacción con
// items** del cliente: render del grid + hit-test + click handlers para
// pickup / drop / sell / right-click-use / hotkey-assign / pet-renaming.
//
// La llaman los paneles de UI/UI_PanelInput.cpp (4-7 sitios) en cada tick:
//   - Main inventory: `Inventory_ClickHandler(InventoryStartX+15, InventoryStartY+200,
//     OffsetInventoryItems, 8, 8, 0)`
//   - Trade slots (own/peer): grids 8x4
//   - Warehouse: 8x15 con flag=1 (sell mode) o flag=0 (open mode)
//   - Mix: 8x4
//
// La firma original en IDA es:
//   void __cdecl sub_4D23B0(char *a1, int a2, short *a3, int a4, int a5,
//                            char a6)
// Donde:
//   a1 = origin_x  (top-left grid X en pantalla)
//   a2 = origin_y  (top-left grid Y)
//   a3 = pointer al ITEM array (Inventory / Trade / Warehouse / Mix)
//   a4 = grid width (typically 8)
//   a5 = grid height (8 / 4 / 15)
//   a6 = mode flag:
//        0 = inventory mode (left-click pickup, right-click use, hotkey)
//        1 = modo venta (el click izquierdo vende el item al NPC vía el paquete 0x32)
//
// **Anti-tamper noise omitido** per project policy:
//   - Bloques XOR con keys v263..v294 alrededor de cada packet send
//   - HashTable encrypt/decrypt sobre CharacterMachine (sub_4041E0,
//     sub_403F80, sub_404280, sub_404330, sub_404370, sub_404400, sub_423710)
//   - Repeated key init + reverse loops (compiler artifact / anti-tamper)
//
// Lo que SÍ está aquí (game logic):
//   - Hit-test mouse over cell + multi-cell footprint highlight
//   - Pickup: qmemcpy slot bytes → pPickedItem buffer + set source slot
//   - Venta a NPC: arma el paquete 0x32 y lo manda por el socket
//   - Repair: build packet 0x35 (sub-mode 1 / 2 / 3)
//   - Use potion/scroll: build packet 0x29 + EnableUse=10 cooldown
//   - Right-click "open scroll" specials: 0x49 sub 0x91 type 1/2 (item 467/434)
//   - Right-click pet egg (item 431): qmemcpy slot a PreviewItemData + ShowCheckBox
//   - Right-click default: pickup with WarehouseOpened auto-drop logic
//   - Ctrl+Q/W/E hotkey assignment: QKeyItemType[slot] = item type
//
// Cadena: Inventory_ClickHandler → pPickedItem set → Inventory_DropDispatch (drop
// dispatcher) → SendRequestEquipmentItem.



// ── Globals referenced (declared elsewhere) ──────────────────────────────────
extern "C" {
    extern BYTE  OffsetInventoryItems[];   // HUD_Pass3.cpp — main inv (8x8 + 12 wear)
    extern BYTE  OffsetTradeItems[];       // HUD_Pass3.cpp — trade grid
    extern BYTE  OffsetMixItems[];
    extern BYTE  OffsetWarehouseItems[];
    extern BYTE  Inventory[];              // HUD_Pass3.cpp — shop/trade-in pool
}

// Alias que usa el guard de la RAMA A del dispatch de clicks. Per IDA L396-399, el
// shared `Inventory` pool (shop/trade-in) skips click handling.
static BYTE* const g_InventoryPoolForClickGuard = Inventory;

// IDA aliases for our DAT_ globals
#define pPickedItem        (*(BYTE(*)[0x44])PickedItemData)
#define dword_7E91388      ItemPickedFlag        // pickup-active flag
#define dword_7EA9800      InventoryBasePtr        // current inv base ptr
// ItemRenderMode NO existe: en el binario 0x7EA9844 es un BYTE flag (bSell).
// La "posicion del item agarrado" vive en Inventory[32].Type → macro ItemPickedPos.
#define byte_7EA9844       (*((BYTE*)&ItemRenderMode))   // first byte of 0x07EA9844 = mode flag
#define byte_83A42EB       AutoDropTriggerFlag        // auto-drop trigger flag
#define dword_55CC16C      SocketClientSendBufferLength        // queued send buffer cursor
// IDA separa 0x05826D18 (lo escribe ProtocolCore y lo lee sub_4D23B0: cooldown
// de COMPRA) de 0x05826D1C (InitGame, ReceiveLife, ReceiveDurability: cooldown
// de equipar/usar, `EnableUse`). No unificarlos: comprar bloquearía el equipar.

// CheckInventory: aliasa el puntero al ITEM del slot bajo el mouse que usa Scene_MapTick
// to dispatch RenderItemInfo (tooltip). El símbolo es `CheckInventoryPtr` (Scene_MapTick
// lo pasa como 3er arg a RenderItemInfo), no `MenuF1ItemType`, que es estado del
// input de texto (sub_494520).
extern uintptr_t CheckInventoryPtr;                     // IDA `CheckInventory`
#define CheckInventory     CheckInventoryPtr

// Tabla de hotkeys en QKeyItemType[3] (Q/W/E) — los globals ya están declarados como
// `int` in globals.h.
// (Indexamos QKeyItemType como un array de 3 int para guardar los hotkeys.)

// byte_7EA5249: slot de inventario del item que abrio el dialogo (campo +9
// del ITEM copiado en PreviewItemData).
#define DAT_07ea5249_byte  (PreviewItemData[9])

// Posiciones del overlay del baúl (se usan en la rama del click derecho por defecto).
// PinDialogOriginX/cc están declarados en globals.h.

// BuyCost (0x05826D18) = cooldown de COMPRA (lo escribe ProtocolCore, lo lee
// sub_4D23B0). Nuestro repair usa `EnableUse` como coincidencia más cercana - el
// valor numérico sigue el repair-cooldown frames.

// Índices de los IDs de mensaje "trade ocupado" / "no podés usar esto" — declarados como DWORD o
// char en globals.h, y se acceden con aritmética de offsets sobre UIChatLogWindow_AddText.
// En el original de IDA, byte_7EAA184/188/18C son strings de id de slot. Nuestro build
// los referencia vía la familia TradeOpened, que tiene otra semántica —
// los mensajes se mandan con ID vacío porque la UI del chat lo acepta así.

// ── Declaraciones adelantadas de los helpers que usamos ──────────────────────
void __cdecl ShowCheckBox(int mode, int x, int y);   // definida más abajo
void __cdecl CreateOkMessageBox(char* strMsg);
void __cdecl DeleteBug(intptr_t Owner);

// PressKey/sub_4D6020: los provee Input.cpp — no siempre están expuestos
// por un header. Los declaramos acá inline. Los dos tienen que ser `__cdecl` sin
// mangling, igual que las implementaciones que ya existen.
extern int  __cdecl PressKey(int vk);
extern unsigned int __cdecl ItemMove_SnapMouseToEmptySlot(int origin_x, int origin_y,
                                                           const void* inv_base, int grid_w, int grid_h);

// Latches de MousePosition para el pickup con click derecho. En IDA los originales están en
// 0x083a42e0 / 0x083a42e4, pero en nuestro build esas direcciones se superponen con CameraAngle
// — usamos statics locales al archivo para no pisar el estado de la cámara.
// IDA dword_83A42E0 / dword_83A42E4: el mouse al momento del click derecho.
// Los lee LABEL_808 de sub_4D6470 (Inventory_DropItemEx) para devolver el
// cursor despues del quick-move al baul.
DWORD g_PickupLatchX = 0;
DWORD g_PickupLatchY = 0;

// Trade item array (declared in HUD_Pass3.cpp). Some translation units
// ya lo exponen con linkage C; si nuestra referencia no enlaza, la
// capa de compatibilidad de abajo usa un offset dentro del pool OffsetInventoryItems.
extern "C" BYTE OffsetWarehouseItems[];   // declared in HUD_Pass3.cpp
extern "C" BYTE OffsetTradeItems[];

// ── sub_4D6020 (367 bytes) — port FIEL desde IDA ────────────────────────────
// Busca un slot vacío en la grilla destino donde entre pPickedItem, y después
// engancha el cursor del mouse (MouseX/MouseY) al centro de
// ese slot. Devuelve 1 si lo encontró, 0 si no.
//
// Args: (origin_x, origin_y, grid_base, grid_w, grid_h)
// IDA: FUN_004d6020
unsigned int __cdecl ItemMove_SnapMouseToEmptySlot(int origin_x, int origin_y,
                                                    const void* grid_base, int grid_w, int grid_h)
{

    short pickedType = *(short*)pPickedItem;
    if (pickedType < 0) return 0;
    ITEM_ATTRIBUTE* attr = (ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase;
    if (!attr) return 0;
    int itemW = attr[pickedType].Width;
    int itemH = attr[pickedType].Height;
    if (itemW <= 0 || itemW > 8 || itemH <= 0 || itemH > 8) return 0;
    int maxX  = grid_w - itemW;
    int maxY  = grid_h - itemH;
    if (maxX < 0 || maxY < 0) return 0;

    // Busca columna por columna de derecha→izquierda, y fila por fila de abajo→arriba
    // (matches IDA's reverse iteration). Look for any rectangle where all
    // (itemW*itemH) cells have Type == 0xFFFF (empty).
    for (int x = maxX; x >= 0; --x) {
        for (int y = maxY; y >= 0; --y) {
            int empty = 0;
            for (int dx = 0; dx < itemW; ++dx) {
                for (int dy = 0; dy < itemH; ++dy) {
                    const BYTE* cell = static_cast<const BYTE*>(grid_base) + 68 *
                                 ((y + dy) * grid_w + (x + dx));
                    // IDA sub_4D6020: libre = Type == 0xFFFF, nada mas.  Key
                    // vale 0 en las celdas NO primarias de un item multi-celda,
                    // asi que no agregar `|| Key <= 0`.
                    if (*(const short*)cell == (short)0xFFFF) {
                        ++empty;
                    }
                }
            }
            if (empty == itemW * itemH) {
                // Snap mouse to slot center
                MouseX = (DWORD)(int)(
                    ((double)itemW * 0.5 + (double)x - 0.5) * 20.0
                    + (double)origin_x);
                MouseY = (DWORD)(int)(
                    ((double)itemH * 0.5 + (double)y - 0.5) * 20.0
                    + (double)origin_y);
                return 1;
            }
        }
    }
    return 0;
}

// Compatibility entry point retained solely for the preserved IDA port module.
// IDA: FUN_004d6020
unsigned int __cdecl ItemMove_SnapMouseToEmptySlotCompat(int origin_x, int origin_y,
                                   const void* grid_base, int grid_w, int grid_h)
{
    return ItemMove_SnapMouseToEmptySlot(origin_x, origin_y, grid_base, grid_w, grid_h);
}

// ── ShowCheckBox (ShowCheckBox, 506 bytes) — port FIEL desde IDA ────────────
// Opens a 2-button (Yes/No) confirmation dialog. The dialog uses the same
// `g_lpszMessageBoxCustom` 7×38 buffer as `CreateOkMessageBox`, plus 2
// button-rect descriptors for the Yes/No clickable areas.
//
// Args:
//   num     = cantidad de líneas de mensaje adicionales (después de la línea de título)
//   index   = GlobalText[index..index+num-1] = body text rows
//   message = which dialog template:
//               153 = "Really use pet egg?" (item 431 right-click)
//                 1 = "Sell this item?" (shop sell-confirm)
//                 2 = "¿Tirar este item al piso?" (confirmación de drop)
//                 3 = generic NPC sell confirm
//
// Returns: TRUE always (matches IDA — never errors out).
extern char MessageBoxCustomBuf[7 * 0x26];      // g_lpszMessageBoxCustom (266 bytes)
// DialogButtonRects (2 entradas × 5 ints) y su alias DialogButton1Rect (= entrada 1)
// vienen de globals.h — NO redeclarar aca: DialogButton1Rect es un macro que
// proyecta dentro de DialogButtonRects, y declararlo como array independiente
// dejaba los botones Yes/No escritos en memoria que el render no lee.

// NextErrorMessage vive en InGameUiStateNext.
extern DWORD InGameUiState;               // ErrorMessage (currently-shown dialog)
extern DWORD InGameUiStateNext;               // NextErrorMessage (queued)
#define ErrorMessage      InGameUiState
#define NextErrorMessage  InGameUiStateNext

void __cdecl ShowCheckBox(int num, int index, int message)
{
    char* lpMessageLines = MessageBoxCustomBuf;        // 7 × 38-byte line buffer
    int   numLines = num;

    if (message == 153) {
        // Special case: pet egg rename dialog. Build dynamic title with
        // the egg's "level" → pet kind (Demon/Spirit/Drake/etc.).
        char Buffer[52];
        memset(Buffer, 0, 50);
        if (*(short*)PreviewItemData == 431) {
            int eggKind = (((int)PreviewItemLevel) >> 3) & 0xF;
            const char* kindName = nullptr;
            switch (eggKind) {
            case 0: kindName = GlobalText[168]; break;  // Demon
            case 1: kindName = GlobalText[169]; break;  // Spirit
            case 2: kindName = GlobalText[167]; break;  // ?
            case 3: kindName = GlobalText[166]; break;  // ?
            default:
                kindName = "";
                break;
            }
            if (kindName) snprintf(Buffer, sizeof(Buffer), "%s", kindName);
        }
        snprintf(lpMessageLines, 38, "( %s )", Buffer);
        numLines = num + 1;

        // Las filas del cuerpo (una por cada argumento `num`) salen de GlobalText[index..]
        if (numLines > 1) {
            char* dst = lpMessageLines + 38;
            for (int i = 0; i < num; ++i) {
                snprintf(dst, 38, "%s", GlobalText[index + i]);
                dst += 38;
            }
        }
    } else {
        // Generic case: copy `num` lines starting from GlobalText[index].
        if (num > 0) {
            char* dst = lpMessageLines;
            for (int i = 0; i < num; ++i) {
                snprintf(dst, 38, "%s", GlobalText[index + i]);
                dst += 38;
            }
        }
        numLines = num;
    }
    g_iNumLineMessageBoxCustom = numLines;
    // El render de las líneas del message box (UI_StatsPanel case 0x97/0x99) usa
    // MessageBoxLineCount como count del loop; en el binario es la misma dirección que
    // g_iNumLineMessageBoxCustom, en nuestro build están separados: se setean ambos.
    extern DWORD MessageBoxLineCount;
    MessageBoxLineCount = (DWORD)numLines;

    // Yes button rectangle: id=1 at (21, 90) size 70x21 → DialogButtonRects[0..4]
    DialogButtonRects[0] = 1;
    DialogButtonRects[1] = 21;
    DialogButtonRects[2] = 90;
    DialogButtonRects[3] = 70;
    DialogButtonRects[4] = 21;

    // No button rectangle: id=3 at (120, 90) size 70x21 → DialogButton1Rect[0..4]
    DialogButton1Rect[0] = 3;
    DialogButton1Rect[1] = 120;
    DialogButton1Rect[2] = 90;
    DialogButton1Rect[3] = 70;
    DialogButton1Rect[4] = 21;

    if (message != 0) {
        // Mostrar este mensaje — encolarlo si ya hay otro diálogo arriba.
        if (ErrorMessage != 0) {
            NextErrorMessage = (DWORD)message;
        } else {
            ErrorMessage = (DWORD)message;
        }
    } else {
        // message==0: desencola (descarta el actual y muestra el siguiente)
        ErrorMessage     = NextErrorMessage;
        NextErrorMessage = 0;
    }
}

// PressKey helper (Input.cpp)
extern int __cdecl PressKey(int vk);

// Build & send a C1-header packet [C1][size][header...payload].
//
// No incrementar acá `LegacyPacketSerialSend` (g_byPacketSerialSend): el serial sólo
// viaja en los frames C3/C4 y el server sólo avanza su contador con esos
// (CSerialCheck::CheckSerial). El bump lo hace gNetwork.Send, que es
// quien escribe el serial en el frame.

// SendC1Packet — envuelve un payload en frame C1 y lo manda.
//
// Delega en gNetwork.SendC1, que aplica el chain-XOR (el server aplica
// `XorData` a TODO frame C1) y resuelve el frame contra la tabla de
// HackPacketCheck.
static void SendC1Packet(BYTE* payload, int payloadSize)
{
    if (payloadSize <= 0 || payloadSize > 250) return;

    BYTE pkt[256];
    pkt[0] = 0xC1;
    pkt[1] = (BYTE)(payloadSize + 2);   // total size = header(2) + payload
    memcpy(pkt + 2, payload, payloadSize);
    gNetwork.SendC1(pkt, payloadSize + 2);
}

// Envío C3 (CSimpleModulus + serial) para los opcodes de tienda
// que el server exige con Encrypt=1 (HackPacketCheck.txt): 0x32 buy, 0x33 sell,
// 0x23 drop; como C1 el server los rechaza y cierra la conexión.
// gNetwork.Send arma [C1][len][head]..., pisa len con el serial,
// aplica chain-XOR + CSM y emite el frame C3 final.
static void SendC3Packet(BYTE* payload, int payloadSize)
{
    if (payloadSize <= 0 || payloadSize > 250) return;
    BYTE pkt[256];
    pkt[0] = 0xC1;
    pkt[1] = (BYTE)(payloadSize + 2);   // total size (gNetwork.Send lo pisa con serial)
    memcpy(pkt + 2, payload, payloadSize);
    gNetwork.Send(pkt, payloadSize + 2);
}

// Tile del terreno donde dropear un item al suelo. El server (CGItemDropRecv)
// usa x/y como TILE del mapa y valida cercanía al player.
//
// IDA (sub_4DF410) manda `(int)(xf * 0.0099999998)` y `(int)(yf * ...)`, donde
// xf/yf son CollisionPosition, el punto del terreno bajo el CURSOR:
//     TerrainPickPosX / TerrainPickPosY, los mismos que ya usa el click-to-move
//     (Combat_Targeting.cpp) con la formula identica `* 0.01f`.
// MU 5.2 lo confirma (NewUIMyInventory.cpp L512-515):
//     RenderTerrain(true);
//     if (RenderTerrainTile(SelectXF, SelectYF, (int)SelectXF, (int)SelectYF, ...))
//         SendRequestDropItem(slot, (int)(CollisionPosition[0] / TERRAIN_SCALE),
//                                   (int)(CollisionPosition[1] / TERRAIN_SCALE));
// o sea el pick de terreno se valida ANTES de mandar.
// Devuelve false si el cursor no esta sobre terreno: IDA hace `return` en ese
// caso (sub_4DF410 L1070-1073) y el item queda en la mano.
static bool GetHeroDropTile(BYTE* outX, BYTE* outY)
{
    *outX = 0; *outY = 0;

    // Pick del terreno bajo el cursor (mismo patron que Combat_Targeting).
    RenderTerrain('\x01');                    // RenderTerrain(true): arma el rayo
    const int gridX = (int)*(float*)&SelectXF;   // SelectXF
    const int gridY = (int)*(float*)&SelectYF;   // SelectYF
    if (!RenderTerrainTile(*(int*)&SelectXF, *(int*)&SelectYF,
                      gridX, gridY, 1.0f, 1, 1))
        return false;
    *outX = (BYTE)(int)(TerrainPickPosX * 0.01f);   // CollisionPosition[0]
    *outY = (BYTE)(int)(TerrainPickPosY * 0.01f);   // CollisionPosition[1]
    return true;
}

extern "C" void __cdecl SyncPickedItemVisualState(void);

// Devuelve el item agarrado a su slot de origen y suelta el cursor.
// Se usa al cancelar los diálogos de confirmación (venta / drop al suelo).
// No es `static`: la usa tambien el handler del 0x33 (venta rechazada por el
// server) en Net/Net_Process.cpp.
void RestorePickedItemToSource(void)
{
    if (dword_7E91388 == 0) return;
    BYTE* srcPool = dword_7EA9800;
    int   srcSlot = (int)SourceInvSlot;
    if (srcPool && srcSlot >= 0) {
        // Reconstruir los bytes "wire" desde el ITEM struct guardado y
        // re-insertarlo en su celda original.
        BYTE wire[ITEM_INFO_SIZE];
        ItemWire_FromItem((const BYTE*)pPickedItem, wire);
        int gridH = (srcPool == &OffsetWarehouseItems[0]) ? 15
                  : ((srcPool == &OffsetInventoryItems[0]) ? 8 : 4);
        InsertInventoryItem(srcPool, 8, gridH, srcSlot, wire, 1);
    }
    dword_7E91388 = 0;
    memset(pPickedItem, 0, 0x44);
    dword_7EA9800 = 0;
    SourceInvSlot  = 0xFFFFFFFFu;
    ItemMoveInFlightFlag  = 0;
}

// ─────────────────────────────────────────────────────────────────────────────
// UI_Main — port FIEL desde IDA decompile `004CCE00_UI_Main.c` (1455 bytes).
//
// Saca del grid de inventario el item recién levantado, limpiando su
// huella multi-celda (Type=-1, Level=0). Para los slots de equipo del inventario
// principal, también limpia el slot de equipo correspondiente de CharacterMachine y
// updates Hero's equip pointers (Lefthand=624, Righthand=648, Pet=696).
//
// Anti-tamper hash-table noise around CharacterMachine ref-count omitted
// per project policy.
// ─────────────────────────────────────────────────────────────────────────────
// IDA: sub_4CC270 (0x004CC270) — compara dos items del mismo tipo.
// Devuelve 2 si el tipo es distinto, 0 si no se distinguen, -1 si `n` es mejor
// que `p` y 1 si es peor.  IDA recibe los dos ITEM por valor (17 y 12 DWORD);
// los offsets de abajo son los del struct en memoria.
extern "C" int __cdecl Item_CompareForTradeHistory(const BYTE* p, const BYTE* n)
{
    if (*(short*)p != *(short*)n) return 2;
    if (AsItem(p)->Class != AsItem(n)->Class) return 0;
    const int lp = (AsItem(p)->Level >> 3) & 0xF;
    const int ln = (AsItem(n)->Level >> 3) & 0xF;
    if (lp != ln) return (lp < ln) ? -1 : 1;

    const int sp = (AsItem(p)->Level >> 7) & 1, sn = (AsItem(n)->Level >> 7) & 1;
    if (sp < sn) return -1;
    if (sp > sn) return 1;
    const int ep = AsItem(p)->Option1 & 0x3F, en = AsItem(n)->Option1 & 0x3F;
    if (ep < en) return -1;
    if (ep > en) return 1;
    if (AsItem(p)->SpecialNum < AsItem(n)->SpecialNum) return -1;
    if (AsItem(p)->SpecialNum > AsItem(n)->SpecialNum) return 1;
    int fp = 0, vp = 0, fn = 0, vn = 0;
    for (int i = 0; i < AsItem(n)->SpecialNum; ++i) {
        if (p[37 + i] >= 0x3C && p[37 + i] <= 0x3F) { fp = 1; vp = p[45 + i]; }
        if (n[37 + i] >= 0x3C && n[37 + i] <= 0x3F) { fn = 1; vn = n[45 + i]; }
    }
    if (AsItem(n)->SpecialNum) {
        if (fp < fn || vp < vn) return -1;
        if (fp != fn && vp != vn) return 1;
    }
    if (AsItem(p)->Durability > AsItem(n)->Durability) return 1;
    return (AsItem(p)->Durability < AsItem(n)->Durability) ? -1 : 0;
}

// IDA: sub_4CC530 (0x004CC530) — recuerda un item valioso recibido por trade
// en la lista de 32 entradas 0x07E11F78 (TradeItemList): alas y pets
// (384..390, 399, 416..419, 461/462/464), items +5 o mas y excellent.  Si ya
// hay uno igual o mejor no hace nada; si el nuevo es mejor lo reemplaza; si no
// esta, lo agrega en la primera entrada libre.
extern "C" void __cdecl Item_TradeHistoryAdd(int slot, BYTE* pool)
{
    BYTE* const item = pool + 68 * slot;
    const short t = *(short*)item;
    if (!((t >= ITEM_HELPER_ANGEL && t <= ITEM_HELPER_DINORANT) || t == ITEM_JEWEL_BLESS || t == ITEM_JEWEL_SOUL || t == ITEM_JEWEL_LIFE ||
          (t >= ITEM_WING_ELF && t <= ITEM_WING_DARKNESS) || t == ITEM_JEWEL_CHAOS ||
          ((item[4] & 0x78) > 0x20 && t < ITEM_WING_ELF) || (item[27] & 0x3F)))
        return;

    bool sameTypeKept = false;
    for (int i = 0; i < 32; ++i) {
        BYTE* entry = TradeItemList + 68 * i;
        if (*(short*)entry == -1) continue;
        const int r = Item_CompareForTradeHistory(entry, item);
        if (r == 0) return;
        if (r == -1) { memcpy(entry, item, 0x44); return; }
        if (r != 2) sameTypeKept = true;
    }
    if (sameTypeKept) return;
    for (int i = 0; i < 32; ++i) {
        BYTE* entry = TradeItemList + 68 * i;
        if (*(short*)entry == -1) { memcpy(entry, item, 0x44); return; }
    }
}

extern "C" void __cdecl UI_Main(int slot_idx, short* inv_base, unsigned int gridW)
{
    if (slot_idx == 255) return;   // sentinel: no-op
    // IDA L67-70: al sacar un item del trade del otro jugador se recuerda.
    if ((BYTE*)inv_base == &Inventory[0])
        Item_TradeHistoryAdd(slot_idx, (BYTE*)inv_base);

    auto clear_footprint = [&](ITEM* slot) {
        if (!slot) return;
        short type = slot->Type;
        if (type == -1) return;

        ITEM_ATTRIBUTE* attr = &((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase)[type];
        int width = attr->Width;
        int height = attr->Height;
        int y = slot->y;
        while (y < slot->y + height) {
            unsigned int rowBase = gridW * y;
            int x = slot->x;
            while (x < slot->x + width) {
                short* cell = &inv_base[34 * rowBase + 34 * x];
                *cell = -1;
                *((DWORD*)cell + 14) = 0;
                ++x;
            }
            ++y;
        }
    };

    // Branch 1: a2 != OffsetInventoryItems → trade/warehouse/mix grids.
    // Just clear the footprint at slot[a1] — no equip-slot bookkeeping.
    if ((BYTE*)inv_base != (BYTE*)&OffsetInventoryItems[0]) {
        ITEM* slot = &((ITEM*)inv_base)[slot_idx];
        if (slot->Type == -1) return;
        clear_footprint(slot);
        return;
    }

    // Branch 2: main inventory (a3 == OffsetInventoryItems).
    if (slot_idx >= 12) {
        ITEM* slot = &((ITEM*)inv_base)[slot_idx - 12];
        if (slot->Type == -1) return;
        clear_footprint(slot);
        return;
    }

    // Branch 3: equipment slot 0..11. Clear the corresponding wear slot
    // en CharacterMachine (+536 para la fila de la mano izquierda).
    static const int kEquipSlotToByteOffset[12] = {
        536, 604, 672, 740, 808, 876, 944, 1012, 1080, 1148, 1216, 1284
    };

    BYTE* CM = (BYTE*)CharacterMachinePtr;
    if (CM == nullptr) return;
    BYTE* wearSlot = CM + 68 * slot_idx + 536;
    if (*(WORD*)wearSlot != 0xFFFF) {
        // El slot queda en el MISMO estado que produce `WriteEquipmentSlot(slot, -1, …)`
        // (memset + Type=-1), que es también el que manda el server en el snapshot
        // F3/10. Un clear parcial dejaría el campo Level (+4) del item sacado, y
        // SetCharacterClass lo copiaría al body-part por defecto (glow sobre el
        // cuerpo desnudo).
        memset(wearSlot, 0, sizeof(ITEM));
        *(WORD*)(wearSlot + 0) = 0xFFFF;
        *(DWORD*)(wearSlot + 56) = 0xFFFFFFFFu;

        // Ajustes del puntero al héroe para los slots de equipo conocidos.
        BYTE* heroPtr = (BYTE*)Hero;
        if (heroPtr) {
            switch (slot_idx) {
            case 0:  // Lefthand weapon
                *(WORD *)&AsCharacter(heroPtr)->Weapon[0].Type = 0xFFFF;
                AsCharacter(heroPtr)->Weapon[0].Option1 = 0;
                break;
            case 1:  // Righthand weapon
                *(WORD *)&AsCharacter(heroPtr)->Weapon[1].Type = 0xFFFF;
                AsCharacter(heroPtr)->Weapon[1].Option1 = 0;
                break;
            case 8:  // Pet (Helper)
                DeleteBug((intptr_t)heroPtr);
                *(WORD *)&AsCharacter(heroPtr)->Helper.Type = 0xFFFF;
                AsCharacter(heroPtr)->Helper.Option1 = 0;
                break;
            default:
                break;
            }
        }
    }

    if (inv_base == (short*)Inventory) {
        SortInventory(inv_base);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Inventory_ClickHandler — port FIEL desde IDA `004D23B0_sub_4D23B0.c` (14783 bytes).
// Inventory grid render + click dispatcher.  See file header for signature.
// ─────────────────────────────────────────────────────────────────────────────
void __cdecl Inventory_ClickHandler(char* origin_x, int origin_y, short* inv_base,
                          int grid_w, int grid_h, char mode_flag)
{

    // ── Guards (IDA lines 307-318) ──────────────────────────────────────────
    bool wasClick = (MouseLButtonPush != 0);


    if (grid_h <= 0)                { return; }

    // No poner Color = 0 en todo el pool acá: el reset lo hace sub_4E6550 una vez
    // por frame, antes de esta funcion y de sub_4DF410. Esta funcion tambien se
    // llama desde el RENDER, despues del marcado del drop, y borraria esas marcas.

    if ((int)EnableUse > 0)         { return; }
    // ItemMoveInFlightFlag es el guard "item-move en vuelo": se setea al mandar el 0x24 y
    // sólo lo limpia la RESPUESTA del server (ItemMove_ClearPickedState).
    // Desviación: timeout de seguridad, si lleva >2 s seteado se libera (si no, un
    // move perdido bloquearía el inventario/baúl para siempre).
    if (ItemMoveInFlightFlag != 0) {
        static DWORD s_guardSince = 0;
        DWORD now = Platform::GetTimer().Ticks();
        if (s_guardSince == 0) s_guardSince = now;
        else if (now - s_guardSince > 2000) {
            s_guardSince = 0;
            ItemMoveInFlightFlag = 0;
        }
        if (ItemMoveInFlightFlag != 0) {
            return;
        }
    } else {
        static DWORD s_guardReset = 0; (void)s_guardReset;
    }
    if (dword_7E91388 > 0)          { return; }

    int rowStride = 68 * grid_w;              // bytes per row in the inv array

    // ── Outer loop: rows ────────────────────────────────────────────────────
    for (int row = 0; row < grid_h; ++row) {
        int      rowY    = origin_y + 20 * row;
        char*    rowX    = origin_x;
        short*   rowSlot = inv_base + (34 * grid_w) * row;

        // ── Inner loop: columns ─────────────────────────────────────────────
        for (int col = 0; col < grid_w; ++col, rowX += 20, rowSlot += 34) {
            int cellX = (int)(uintptr_t)rowX;
            int cellY = rowY;

            // Hit-test: el mouse está adentro de esta celda Y el slot tiene un item
            if ((int)MouseX < cellX || (int)MouseX >= cellX + 20 ||
                (int)MouseY < cellY || (int)MouseY >= cellY + 20 ||
                rowSlot[0] == -1)
            {
                // Asignación de hotkey (Ctrl+Q/W/E) cuando no se está sobre un item
                // activo — líneas 1010-1023 de IDA. Se queda con el
                // hovered slot via CheckInventory.
                continue;
            }
            // DIAG: cell passed hit-test
            if (MouseLButtonPush != 0) {
            }

            // ── Hovered cell with item: highlight footprint (color=2) ──────
            // Guards defensivos: ItemAttributeBase sin inicializar (loader race) o `type` fuera
            // de rango darían `attr + type*64` inválido.
            ITEM_ATTRIBUTE* attr = (ITEM_ATTRIBUTE*)(uintptr_t)ItemAttribute_Base();
            if (!attr) { continue; }
            short typeRaw   = rowSlot[0];
            if (typeRaw < 0 || typeRaw >= ITEM_MAX_EX) { continue; }
            int   type      = (int)(unsigned short)typeRaw;
            BYTE  slotX     = ((BYTE*)rowSlot)[62];
            BYTE  slotY     = ((BYTE*)rowSlot)[63];

            // Normaliza las sub-celdas bajo el mouse al slot de origen real del item.
            // El inventario guarda el origen (x,y) en cada celda de la huella; la lógica
            // de IDA siempre razona desde ese origen, no desde la celda arbitraria
            // donde cayó el mouse.
            if ((int)((ITEM*)rowSlot)->Key <= 0) {
                if ((int)slotX < grid_w && (int)slotY < grid_h) {
                    short* originSlot = (short*)(inv_base + 34 * (grid_w * (int)slotY + (int)slotX));
                    short originType = originSlot[0];
                    if (originType >= 0 && originType < ITEM_MAX_EX) {
                        rowSlot = originSlot;
                        typeRaw = originType;
                        type = (int)(unsigned short)originType;
                        slotX = ((BYTE*)rowSlot)[62];
                        slotY = ((BYTE*)rowSlot)[63];
                    }
                }
            }

            int   itemW     = attr[type].Width;
            int   itemH     = attr[type].Height;
            if (itemW <= 0 || itemW > 8 || itemH <= 0 || itemH > 8) {
                if (MouseLButtonPush) {
                }
                continue;
            }
            if ((int)slotX + itemW > grid_w) {
                if (MouseLButtonPush) {
                }
                continue;
            }
            if ((int)slotY + itemH > grid_h) {
                if (MouseLButtonPush) {
                }
                continue;
            }

            for (int yy = 0; yy < itemH; ++yy) {
                int cellRow = (slotY + yy) * grid_w;
                for (int xx = 0; xx < itemW; ++xx) {
                    int idx = cellRow + slotX + xx;
                    BYTE* p = (BYTE*)(inv_base + 34 * idx) + 64;
                    // Don't overwrite the special "currency" highlight (=99).
                    if ((BYTE*)inv_base != (BYTE*)&OffsetInventoryItems[0] || *p != 99) {
                        *p = 2;
                    }
                }
            }

            CheckInventory     = (intptr_t)rowSlot;
            byte_7EA9844       = (BYTE)mode_flag;

            // ── Escribe los globals de posición del tooltip (sx/sy en IDA) ──
            // Scene_MapTick los lee en cada frame y se los pasa a
            // RenderItemInfo. Per IDA L388-395:
            //   sx = origin_x + 20*slotX + 20*ItemAttribute[type].Width / 2
            //   sy = origin_y + 20*slotY
            extern DWORD TooltipPosX;   // tooltip X (= IDA `sx`)
            extern DWORD TooltipPosY;   // tooltip Y (= IDA `sy`)
            TooltipPosX = (DWORD)((int)(uintptr_t)origin_x +
                                   20 * (int)slotX + 20 * itemW / 2);
            TooltipPosY = (DWORD)(origin_y + 20 * (int)slotY);

            int gridSlotIdx    = grid_w * slotY + slotX;

            // ── RAMA A: per IDA L396-399, cuando la grilla bajo el mouse es el
            // pool compartido `Inventory` (= el pool de entrada de tienda/trade), se saltea
            // el dispatch de clicks — ese pool es de sólo lectura del lado del usuario.
            // Antes este chequeo estaba invertido (matcheaba OffsetInventoryItems),
            // lo que silenciaba todos los handlers de click del inventario PRINCIPAL.
            if ((BYTE*)inv_base == g_InventoryPoolForClickGuard)
            {
                // Read-only shop/trade inventory pool — no pickup/sell here.
                continue;
            }

            // ── BRANCH B: mode_flag != 0 → SHOP BUY (click en item de tienda) ──
            // Esta rama sólo la alcanza el shop (único caller con mode_flag=1). Es BUY:
            // clickeás un item del grid de la tienda para comprarlo.
            // Server espera: [C1][04][32][slot], C3-encrypted (PMSG_ITEM_BUY_RECV,
            // HackPacketCheck Encrypt=1; ItemManager.h:63).
            if (mode_flag != 0) {
                if (!MouseLButtonPush) return;   // no LMB push — wait
                if ((int)BuyCost != 0) return;  // buy cooldown activo
                MouseLButtonPush = 0;            // consume click

                int slotIdx = ((BYTE*)rowSlot)[62] + grid_w * ((BYTE*)rowSlot)[63];
                // guarda el precio para que el server pueda confirmar (anti-dupe)
                BuyCost = (DWORD)ItemValue((ITEM*)(inv_base + 34 * slotIdx), 0);

                BYTE pkt[4];
                pkt[0] = 0x32;              // CGItemBuyRecv
                pkt[1] = (BYTE)slotIdx;     // shop slot 0..119
                SendC3Packet(pkt, 2);
                return;
            }

            // ── DIAG: loguea el estado del dispatch justo antes de las ramas ──

            // ── BRANCH C: RepairEnable mode (NPC repair UI active) ─────────
            // IDA: RepairEnable_0 (0x07EAA134).
            if (RepairEnableFlag != 0) {
                // Tipos de item que SE PUEDEN reparar (= armas/armaduras con
                // durability), excluding stackables like potions/jewels.
                // Per IDA lines 579-586.
                const int kind = ItemBehaviorType(type);   // 0.97.20
                if (!((kind >= ITEM_HELPER_ANGEL && kind <= ITEM_HELPER_DINORANT) || kind == 426 || kind == 135 ||
                      kind == 143 || kind >= ITEM_POTION_BASE ||
                      (kind >= 391 && kind <= 403) ||
                      (kind >= 430 && kind <= 435))
                    && MouseLButtonPush)
                {
                    MouseLButtonPush = 0;

                    // Per IDA sub_4D23B0 L588-640 el paquete es
                    //   [C1][05][34][slot][RepairEnable]
                    // = PMSG_ITEM_REPAIR_RECV (ItemManager.h:75), con
                    // RepairEnable = 0 (reparar en NPC) / 1 (auto-reparar).
                    int slotIdx = ((BYTE*)rowSlot)[62] + grid_w * ((BYTE*)rowSlot)[63] + 12;
                    BYTE pkt[4];
                    pkt[0] = 0x34;
                    pkt[1] = (BYTE)slotIdx;
                    pkt[2] = (BYTE)RepairEnable;    // RepairEnable (0=NPC, 1=self)
                    // HackPacketCheck.txt índice 52 (=0x34) → Encrypt=1: el
                    // server exige frame C3. Mandarlo C1 daba "Packet
                    // encryption error" → CloseClient (la desconexión al
                    // reparar).
                    SendC3Packet(pkt, 3);
                }
                continue;
            }

            // ── BRANCH D: Left-click → PICKUP ──────────────────────────────
            if (MouseLButtonPush != 0) {     // MouseLButtonPush
                int sx = ((BYTE*)rowSlot)[62];
                int sy = ((BYTE*)rowSlot)[63];
                int abs = grid_w * sy + sx;
                MouseLButtonPush = 0;

                dword_7EA9800 = reinterpret_cast<BYTE*>(inv_base);
                memcpy(pPickedItem, (BYTE*)(inv_base + 34 * abs), 0x44);
                SyncPickedItemVisualState();

                // Para el inventario principal, el índice del slot de origen incluye el
                // 12 wear slots offset.
                int sourceSlot = abs;
                if ((BYTE*)inv_base == (BYTE*)&OffsetInventoryItems[0]) {
                    sourceSlot += 12;
                }
                SourceInvSlot = (DWORD)sourceSlot;
                ItemPickedPos = sourceSlot;   // era ItemRenderMode (= bSell) — ver globals.h
                InvGridSelCol = (byte)slotX;
                InvGridSelRow = (byte)slotY;
                UI_Main(sourceSlot, inv_base, grid_w);
                dword_7E91388 = 1;          // mark "carrying an item"
                CheckInventory = 0;

                // Trade: cuando el item está en la grilla de trade Y ya
                // confirmed our side (m_bMyConfirm), uncomfirm + tell server.
                if (TradeOpened != 0 &&
                    m_bMyConfirm != 0 &&     // m_bMyConfirm
                    (BYTE*)inv_base == (BYTE*)&OffsetTradeItems[0])
                {
                    m_bMyConfirm = 0;
                    BYTE pkt[3];
                    pkt[0] = 0x3C;            // opcode (= '<' — trade-uncomfirm)
                    pkt[1] = 0x01;
                    pkt[2] = 0;
                    // HackPacketCheck.txt índice 60 (=0x3C) → Encrypt=1.
                    SendC3Packet(pkt, 3);
                }
                PlayBuffer(29, 0, 0);       // pickup sound
                return;
            }

            // ── BRANCH E: Right-click → use item / open dialog ─────────────
            if (MouseRButtonPush != 0) {       // MouseRButtonPush
                MouseRButtonPush = 0;

                int slotIdx = grid_w * ((BYTE*)rowSlot)[63] + ((BYTE*)rowSlot)[62];
                // 0.97.20: qué hace el click derecho se decide por el
                // comportamiento: un consumible agregado se usa como el vanilla
                // que imita.  Los requisitos siguen siendo los de su fila.
                const int useType = ItemBehaviorType(type);

                // ── Item 458 (Teleport scroll) — handled by Teleport check ─
                if (useType == 458) {
                    // IDA sub_4D23B0 L1440: `if ( Teleport ) return;`
                    // Teleport = 0x05826D14 (Teleport).
                    if (Teleport != 0) return;
                    if (WarehouseOpened != 0 || TradeOpened != 0) {
                        UIChatLogWindow_AddText("", GlobalText[474], 2);
                        continue;
                    }
                    if ((int)EnableUse > 0) continue;
                    EnableUse = 10;

                    // IDA 0x004D23B0 builds this as 0x26 and sends it through
                    // the C3/serial path (not as a direct C1 frame).
                    BYTE pkt[5];
                    pkt[0] = 0x26;
                    pkt[1] = (BYTE)(slotIdx + 12);
                    pkt[2] = 0;
                    SendC3Packet(pkt, 3);

                    // Sonido: 33 para el tipo 448, 32 para 449..457.
                    short t = (short)ItemBehaviorType(((short*)(uintptr_t)&OffsetInventoryItems[0])[34 * slotIdx]);
                    if (t == 448) PlayBuffer(33, 0, 0);
                    else if (t >= 449 && t <= 457) PlayBuffer(32, 0, 0);
                    continue;
                }

                // ── Items 467 / 434 — consulta de tiempo del evento ────────
                // Click derecho sobre "Devil's Invitation" (467) o "Cloak of
                // Invisibility" (434): NO entra al evento, pide cuanto falta
                // para que abra. Entrar es aparte, desde el NPC del evento
                // (0x90 Devil Square / 0x9A Blood Castle).
                //
                // Server: PMSG_EVENT_REMAIN_TIME_RECV (Protocol.h:63)
                //     [C1][05][91][EventType][ItemLevel]
                // EventType 1 = Devil Square, 2 = Blood Castle; el server hace
                // `ItemLevel - 1` para indexar el nivel del evento.
                // La respuesta (mismo opcode 0x91) la atiende
                // `Recv_EventZoneOpenTime` en src/Net_Events.cpp.
                //
                // En el decompile de `sub_4D23B0` (raw L1032-1053) `v275 = 73` (0x49) es el
                // byte 12 de la CLAVE XOR, no un opcode; el opcode real es `v301[4] = -111` =
                // 0x91, y el EventType es `v302` (1 para el 467, 2 para el 434).
                if (useType == 467 || useType == 434) {
                    int level = (((int*)rowSlot)[1] >> 3) & 0xF;
                    BYTE pkt[3];
                    pkt[0] = 0x91;
                    pkt[1] = (useType == 467) ? 0x01 : 0x02;   // EventType
                    pkt[2] = (BYTE)level;                   // ItemLevel
                    SendC1Packet(pkt, 3);                   // -> [C1][05][91][..][..]
                    continue;
                }

                // ── Items 448-454 / 456-457 / 468 — potions ───────────────
                if ((useType >= 448 && useType <= 454) ||
                    (useType >= 456 && useType <= 457) ||
                     useType == 468)
                {
                    if (WarehouseOpened != 0) {
                        // Baúl abierto → no se puede usar
                        UIChatLogWindow_AddText("", GlobalText[474], 2);
                        continue;
                    }
                    if (TradeOpened != 0) {
                        UIChatLogWindow_AddText("", GlobalText[474], 2);
                        continue;
                    }
                    if ((int)EnableUse > 0) continue;
                    EnableUse = 10;

                    BYTE pkt[3];
                    // Use the reference client's encrypted C3 envelope.
                    pkt[0] = 0x26;
                    pkt[1] = (BYTE)(slotIdx + 12);
                    pkt[2] = 0;
                    SendC3Packet(pkt, 3);

                    short t = (short)ItemBehaviorType(((short*)(uintptr_t)&OffsetInventoryItems[0])[34 * slotIdx]);
                    if (t == 448)               PlayBuffer(33, 0, 0);
                    else if (t >= 449 && t <= 457) PlayBuffer(32, 0, 0);
                    continue;
                }

                // ── Items 480-511 / 391-398 / 400-403 — scrolls/spells ───
                if ((useType >= 480 && useType < 512) ||
                    (useType >= 391 && useType <= 398) ||
                    (useType >= 400 && useType <= 403))
                {
                    // Class/level/stat requirement gate (per IDA L1278-1283).
                    BYTE* CA = (BYTE*)CharacterAttributePtr;
                    if (CA &&
                        (*(WORD*)(CA + 14) < attr[type].RequireLevel ||
                         *(WORD*)(CA + 26) < ((WORD*)rowSlot)[16]   ||
                         *(WORD*)(CA + 20) < ((WORD*)rowSlot)[14]))
                    {
                        continue;
                    }
                    if (WarehouseOpened != 0 || TradeOpened != 0) {
                        UIChatLogWindow_AddText("", GlobalText[474], 2);
                        continue;
                    }
                    if ((int)EnableUse > 0) continue;
                    EnableUse = 10;

                    BYTE pkt[3];
                    // IDA 0x004D23B0 proves the reference client sends 0x26
                    // through the C3/serial path. A raw C1 0x26 is rejected
                    // by the deployed server and causes an immediate FD_CLOSE.
                    pkt[0] = 0x26;
                    pkt[1] = (BYTE)(slotIdx + 12);
                    pkt[2] = 0;
                    SendC3Packet(pkt, 3);

                    short t = (short)ItemBehaviorType(((short*)(uintptr_t)&OffsetInventoryItems[0])[34 * slotIdx]);
                    if (t == 448)              PlayBuffer(33, 0, 0);
                    else if (t >= 449 && t <= 457) PlayBuffer(32, 0, 0);
                    continue;
                }

                // ── Item 431 (Pet egg) — open ShowCheckBox dialog ─────────
                if (useType == 431) {
                    BYTE* CA = (BYTE*)CharacterAttributePtr;
                    if (CA && *(WORD*)(CA + 14) < 10) {
                        // Por debajo de nivel 10 — muestra el mensaje "todavía no podés usar esto"
                        CreateOkMessageBox(GlobalText[749]);
                    } else {
                        // Copy item data + open the "really name your pet?" box
                        memcpy(PreviewItemData,
                               (BYTE*)(uintptr_t)&OffsetInventoryItems[0] + 68 * slotIdx,
                               0x44);
                        DAT_07ea5249_byte = (BYTE)slotIdx;
                        ShowCheckBox(1, 376, 153);
                    }
                    return;
                }

                // ── Default right-click: pickup-with-warehouse-auto-drop ──
                // (per líneas 1401-1438 de IDA). Igual que el pickup con click izquierdo pero
                // con lógica extra de auto-drop cuando el baúl está abierto.
                dword_7EA9800 = reinterpret_cast<BYTE*>(inv_base);
                memcpy(pPickedItem, (BYTE*)(inv_base + 34 * gridSlotIdx), 68);
                g_PickupLatchX = (DWORD)MouseX;
                g_PickupLatchY = (DWORD)MouseY;

                if ((BYTE*)inv_base == (BYTE*)&OffsetInventoryItems[0]) {
                    // Pickup from main inventory
                    // DESVIACION (DLL RightClickMove.cpp MoveItemToInterface):
                    // además del baúl, el trade y el chaos (sin mezcla en curso).
                    if (TradeOpened != 0) {                         // TradeOpened
                        byte_83A42EB = (char)ItemMove_SnapMouseToEmptySlot(
                            (int)(TradeInventoryStartX + 15),
                            (int)(TradeInventoryStartY + 0x10E),
                            &OffsetTradeItems[0],
                            8, 4);
                    } else if (ChaosMixOpened != 0 && MixState != 1) {  // ChaosMixOpened
                        byte_83A42EB = (char)ItemMove_SnapMouseToEmptySlot(
                            (int)(PinDialogOriginX + 15),
                            (int)(PinDialogOriginY + 0x6E),
                            &OffsetMixItems[0],
                            8, 4);
                    } else if (WarehouseOpened != 0) {
                        // Warehouse open → try auto-drop into warehouse
                        byte_83A42EB = (char)ItemMove_SnapMouseToEmptySlot(
                            (int)(PinDialogOriginX + 15),
                            (int)(PinDialogOriginY + 50),
                            &OffsetWarehouseItems[0],
                            8, 15);
                    } else if (ItemMoveInFlightFlag == 0) {
                        // DESVIACION (DLL RightClickMove.cpp CheckEquipItem):
                        // sin ventana abierta, el item va a su casillero.
                        const int target = RightClickMove_FindEquipSlot((const ITEM*)pPickedItem);
                        if (target >= 0) {
                            const int abs = grid_w * ((BYTE*)rowSlot)[63] + ((BYTE*)rowSlot)[62] + 12;
                            SourceInvSlot = (DWORD)abs;
                            UI_Main(abs, inv_base, grid_w);
                            CheckInventory = 0;
                            TargetInvSlot = (DWORD)target;
                            ItemMoveInFlightFlag = 1;                        // EquipmentItem
                            g_ItemMoveSourcePool = &OffsetInventoryItems[0];
                            g_ItemMoveTargetPool = &OffsetInventoryItems[0];
                            SendRequestEquipmentItem(0, abs, (ITEM*)pPickedItem, 0, target);
                            PlayBuffer(29, 0, 0);
                            return;
                        }
                    }
                    // DESVIACION (DLL ItemStack.cpp CheckItemStackClicked): si no
                    // se movió ni se equipó, un apilable separa una unidad (C1:2B:00).
                    if (!byte_83A42EB) {
                        const ITEM* stackItem = (const ITEM*)pPickedItem;
                        if (ItemStack_GetMaxStack(stackItem->Type, (stackItem->Level >> 3) & 0xF) != 0) {
                            if (TradeOpened || (ChaosMixOpened && MixState != 1) || WarehouseOpened) {
                                UIChatLogWindow_AddText("", GlobalText[474], 2);
                            } else {
                                const BYTE slot = (BYTE)(grid_w * ((BYTE*)rowSlot)[63] + ((BYTE*)rowSlot)[62] + 12);
                                const BYTE pkt[6] = { 0xC1, 0x06, 0x2B, 0x00, slot, 1 };
                                gNetwork.SendC1(pkt, sizeof(pkt));
                            }
                        }
                    }
                    if (byte_83A42EB) {
                        int abs = grid_w * ((BYTE*)rowSlot)[63] +
                                  ((BYTE*)rowSlot)[62] + 12;
                        SourceInvSlot = (DWORD)abs;
                        ItemPickedPos = abs;   // era ItemRenderMode (= bSell) — ver globals.h
                        InvGridSelCol = (byte)slotX;
                        InvGridSelRow = (byte)slotY;
                        UI_Main(abs, inv_base, grid_w);
                        dword_7E91388 = 1;
                        CheckInventory = 0;
                        PlayBuffer(29, 0, 0);
                        return;
                    }
                } else {
                    // Pickup from warehouse / mix / trade
                    // El origen del grid del inventario es (InventoryStartX+15,
                    // InventoryStartY+200) — los VALORES, igual que en el resto de los call sites.
                    // DESVIACION (DLL RightClickMove.cpp): también desde el
                    // trade y el chaos, no sólo con el baúl abierto.
                    if (WarehouseOpened != 0 ||
                        (BYTE*)inv_base == (BYTE*)&OffsetTradeItems[0] ||
                        (BYTE*)inv_base == (BYTE*)&OffsetMixItems[0]) {
                        byte_83A42EB = (char)ItemMove_SnapMouseToEmptySlot(
                            (int)(InventoryStartX + 15),
                            (int)(InventoryStartY + 200),
                            &OffsetInventoryItems[0],
                            8, 8);
                    }
                    if (byte_83A42EB) {
                        int abs = grid_w * ((BYTE*)rowSlot)[63] +
                                  ((BYTE*)rowSlot)[62];
                        SourceInvSlot = (DWORD)abs;
                        ItemPickedPos = abs;   // era ItemRenderMode (= bSell) — ver globals.h
                        InvGridSelCol = (byte)slotX;
                        InvGridSelRow = (byte)slotY;
                        UI_Main(abs, inv_base, grid_w);
                        dword_7E91388 = 1;
                        CheckInventory = 0;
                        PlayBuffer(29, 0, 0);
                        return;
                    }
                }
                memset(pPickedItem, 0, 0x44);
                return;
            } // end right-click

            // ── BRANCH F: Ctrl + Q/W/E → hotkey assignment ─────────────────
            // Per líneas 989-1009 de IDA. Guarda el tipo de item en la tabla de 3 slots
            // table at QKeyItemType[0..2].
            SHORT ctrl = Platform::GetInput().KeyState(0x11);   // VK_CONTROL
            if ((char)((unsigned short)ctrl >> 8) == (char)0x80) {
                int hk = -1;
                if (PressKey(0x51))      hk = 0;   // Q
                else if (PressKey(0x57)) hk = 1;   // W
                else if (PressKey(0x45)) hk = 2;   // E
                if (hk >= 0) {
                    short tt = *(short*)(uintptr_t)CheckInventory;
                    // QKeyItemType[3] is contiguous (Q/W/E hotkey ring).
                    int* hkArr = &QKeyItemType;
                    hkArr[hk] = (int)tt;
                }
            }
        } // end column loop
    } // end row loop
}

// Alias del nombre de IDA (algunos headers pueden referirse a ella como RenderItemsBoxes — el
// nombre canónico de IDA `RenderItemsBoxes` en realidad vive en 0x004E37B0, pero el
// Companion-DLL Offsets.h documentation marks 0x004D23B0 as a related
// "RenderItems" entry — provide a friendlier alias for clarity).
extern "C" void __cdecl Inventory_RenderAndClick(char* origin_x, int origin_y,
                                                  short* inv_base, int grid_w,
                                                  int grid_h, char mode_flag)
{
    Inventory_ClickHandler(origin_x, origin_y, inv_base, grid_w, grid_h, mode_flag);
}

// ─────────────────────────────────────────────────────────────────────────────
// Inventory_DropDispatch — port FIEL desde IDA `004DF410_sub_4DF410.c` (8067 bytes).
//
// Dispatcher de drop del inventario: punto de entrada por frame que llama el tick
// PacketUpdate de la escena (Net_PacketSession.cpp). Cuando el jugador tiene
// un item levantado (ItemPickedFlag > 0), esta función llama a
// `Inventory_DropItem` (FUN_004D6470 = sub_4D6470) up to four times — once
// por cada contexto de inventario visible: principal, trade, baúl y mix. Cada
// llamada intenta soltar el item si el mouse-up cae sobre esa grilla.
//
// If no drop succeeded AND ShopOpened is set: special bless/luck/level
// guards antes de mandar el paquete de venta al NPC. Si no: soltar al piso
// (item-drop packet 0x23).
//
// State machine: ItemActionMode tracks "sell-confirm" / "drop-confirm"
// dialogs spawned via ShowCheckBox(3, ...) — case 1 = sell ok, case 2 =
// drop ok. Both are completed via MultiSelectResultA response (1=yes, 2=no).
//
// Anti-tamper: cada envío de paquete pasa por la misma encriptación XOR /
// hash-table noise pattern documented in Item_ClickHandler.cpp's main
// dispatcher. Skipped per project policy.
// ─────────────────────────────────────────────────────────────────────────────

// Inventory_DropItemEx: real entry point with explicit screen origin/grid
// dimensiones (según la firma de sub_4D6470 en IDA). El camino de drop correcto necesita origin_x
// y origin_y para convertir los píxeles del mouse en celdas de la grilla.
extern unsigned int __stdcall Inventory_DropItemEx(int origin_x, int origin_y,
                                                    BYTE* invBase, int gridW,
                                                    int gridH, int slotType);
extern "C" void Net_SendChaosBoxMix(BYTE type);

static unsigned int CallDropItem(int /*a1*/, int origin_x, int origin_y,
                                  void* invBase, int gridW, int gridH,
                                  int slotType)
{
    return Inventory_DropItemEx(origin_x, origin_y, (BYTE*)invBase,
                                gridW, gridH, slotType);
}

// IDA: sub_4DF410 (0x004DF410)
void __cdecl Inventory_DropDispatch(unsigned int a1, unsigned int /*a2*/)
{
    // ── Header: ChaosMix state machine ───────────────────────────────────────
    // (IDA L200-217). Con ChaosMixOpened, refresca MixType según el contenido de la grilla.
    // Este bloque no depende del item levantado — corre en cada tick.
    extern char ChaosMixOpened;        // ChaosMixOpened
    extern DWORD MixState;       // MixState
    if (ChaosMixOpened != 0) {
        // IDA 004DF410: la receta se deriva de la Chaos Box en cada tick. En
        // el cliente original el tipo 1 podía quedar reservado a variantes de
        // evento recibidas en el talk packet; MuEmu no expone esa variante y
        // usa el enum normal, por lo que conservamos el resultado exacto del
        // reconocedor para el adaptador 0x86.
        MixType = (DWORD)CheckMixRecipe((short*)OffsetMixItems, 8, 4);
        // DESVIACION DLL ChaosMix.cpp: consultar valores de la receta al server.
        gChaosMixRates.Update((int)MixType, (const ITEM*)OffsetMixItems);
    }

    if (ItemMoveInFlightFlag != 0) return;   // EquipmentItem in-flight

    // ── Respuestas de los diálogos de venta, suelo y confirmación de Trade ───
    extern DWORD ItemActionMode;       // estado activo (1=venta, 2=suelo, 3=Trade)
    extern char  MultiSelectResultA;       // dialog response (1=yes, 2=no)
    if (ItemActionMode == 1) {
        if (MultiSelectResultA == 1) {
            // User confirmed sell-to-NPC. Server: [C1][04][33][slot], C3
            // (PMSG_ITEM_SELL_RECV, Encrypt=1).
            ItemActionMode = 0; MultiSelectResultA = 0;
            BYTE pkt[4];
            pkt[0] = 0x33;
            pkt[1] = (BYTE)SourceInvSlot;
            SendC3Packet(pkt, 2);
        } else if (MultiSelectResultA == 2) {
            // Al CANCELAR el confirm, el item vuelve al slot de origen y se suelta el cursor.
            ItemActionMode = 0; MultiSelectResultA = 0;
            RestorePickedItemToSource();
        }
        return;
    }
    if (ItemActionMode == 2) {
        if (MultiSelectResultA == 1) {
            ItemActionMode = 0; MultiSelectResultA = 0;
            // IDA 004DF410 case 2 (L402-431): este dialogo es SOLO la
            // confirmacion del Chaos Mix -- lo abre el boton OK de la Chaos
            // Machine (ChaosMix_HitTest, unico writer de ItemActionMode = 2).  El
            // original pone MixState = 1 y manda C1:03:86 sin mas; para MuEmu
            // se agrega el tipo de receta reconocido localmente.
            MixState = 1;
            Net_SendChaosBoxMix((BYTE)MixType);
        } else if (MultiSelectResultA == 2) {
            ItemActionMode = 0; MultiSelectResultA = 0;
            RestorePickedItemToSource();   // ver nota arriba
        }
        return;
    }
    if (ItemActionMode == 3) {
        // IDA: FUN_004DF410 case 3. SecondPassword_ShowCheckBox abre ShowCheckBox(4,371,151)
        // cuando el latch TradeConfirmLatch sigue activo y la confirmación local fue
        // invalidada. OK rearma el estado alternando m_bMyConfirm y reenvía
        // C1:04:3C:<estado>; Cancel sólo descarta el diálogo.
        if (MultiSelectResultA == 1) {
            ItemActionMode = 0;
            MultiSelectResultA = 0;
            m_bMyConfirm = m_bMyConfirm ? 0 : 1;
            TradeConfirmLatch = 1;

            BYTE pkt[4] = { 0xC1, 0x04, 0x3C, (BYTE)m_bMyConfirm };
            gNetwork.Send(pkt, sizeof(pkt));
        } else if (MultiSelectResultA == 2) {
            ItemActionMode = 0;
            MultiSelectResultA = 0;
        }
        return;
    }

    // ── Dispatcher principal de drop: sólo cuando se está cargando un item ──────
    if (dword_7E91388 == 0) return;

    // Try drop on main inventory grid (8x8, origin = InventoryStart + 15,200)
    unsigned int dropMain = CallDropItem(
        (int)a1,
        (int)(InventoryStartX + 15),
        (int)(InventoryStartY + 200),
        &OffsetInventoryItems[0], 8, 8, 0);
    // Trade grid (8x4, origin = TradeStart + 15,270) if trade open
    unsigned int dropTrade = 0;
    if (TradeOpened != 0) {
        extern DWORD TradeInventoryStartX, TradeInventoryStartY;   // TradeInventoryStartX/Y
        dropTrade = CallDropItem((int)a1,
            (int)(TradeInventoryStartX + 15),
            (int)(TradeInventoryStartY + 270),
            &OffsetTradeItems[0], 8, 4, 1);
    }

    // Warehouse grid (8x15) if warehouse open
    unsigned int dropWH = 0;
    if (WarehouseOpened != 0) {
        dropWH = CallDropItem((int)a1,
            (int)(PinDialogOriginX + 15),
            (int)(PinDialogOriginY + 50),
            &OffsetWarehouseItems[0], 8, 15, 2);
    }

    // Grilla de mezcla del caos (8x4) si está abierta y la mezcla no se está procesando
    unsigned int dropMix = 0;
    if (ChaosMixOpened != 0 && MixState != 1) {
        dropMix = CallDropItem((int)a1,
            (int)(PinDialogOriginX + 15),
            (int)(PinDialogOriginY + 110),
            &OffsetMixItems[0], 8, 4, 3);
    }

    // ── Mouse-up → drop didn't land in any inventory: shop sell or ground ──
    // A successful grid drop leaves the mouse edge set until the next input
    // update.  The fallback must therefore be gated by the return values, not
    // merely by MouseLButtonPush: otherwise the Chaos panel cancel path restores
    // the source after it has already sent its authoritative 0x24 request.
    const bool gridDropSent = (dropMain || dropTrade || dropWH || dropMix);
    if (gridDropSent) {
        MouseLButtonPush = 0;
        return;
    }
    if (MouseLButtonPush) {
        // El panel Chaos real consume el click en toda su superficie antes de
        // que el dispatcher llegue al fallback de soltar al suelo. Mientras se
        // conserva el render genérico, esa capa de hit-test no existe y un
        // drop apenas fuera de la grilla 8x4 podía caer en 0x23 o, en el borde
        // derecho, filtrarse a EquipmentHitTest.  El rectángulo es el panel
        // izquierdo de Chaos (origen dword_7EAA0C8/CC, ancho 190) más su borde
        // de 5 px, que coincide con la franja observada x=451.
        if (ChaosMixOpened != 0 &&
            (int)MouseX >= (int)PinDialogOriginX &&
            (int)MouseX <  (int)PinDialogOriginX + 195 &&
            (int)MouseY >= (int)PinDialogOriginY &&
            (int)MouseY <  (int)PinDialogOriginY + 450)
        {
            MouseLButtonPush = 0;
            MoveDebounceCounter = 0;
            MouseUpdateTimeMax = 6;
            RestorePickedItemToSource();
            return;
        }

        // Soltar sobre una casilla de equipo no es tirar al suelo: `sub_4D6470` no
        // maneja las casillas de equipo (cubre las 4 grillas) y devuelve 0 apenas la
        // celda calculada da negativa, que es toda la zona arriba del grid
        // (mouseY < InventoryStartY+200). Esa región la maneja sub_4CDC70
        // (Item_EquipSlotLogic, desde sub_4E6550), así que acá se sale SIN consumir el click
        // para que le llegue.
        if (!dropMain && !dropTrade && !dropWH && !dropMix &&
            InventoryOpened != 0 &&
            (int)MouseX >= (int)InventoryStartX &&
            (int)MouseY <  (int)(InventoryStartY + 200))
        {
            return;
        }

        MouseLButtonPush = 0;
        // NB: MouseUpdateTime (MoveDebounceCounter) and MouseUpdateTimeMax
        // (MouseUpdateTimeMax) se resetea para hacer debounce de la UI en el frame siguiente.
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;

        if (!dropMain && !dropTrade && !dropWH && !dropMix) {
            short pickType = *(short*)pPickedItem;
            int   pickLevel = (((int*)pPickedItem)[1] >> 3) & 0xF;

            // Shop NPC open + mouse over shop area → sell-with-confirm
            if (ShopOpened != 0   // ShopOpened
                && (int)MouseX >= (int)(PinDialogOriginX + 15)
                && (int)MouseX <  (int)(PinDialogOriginX + 195)
                && (int)MouseY >= (int)(PinDialogOriginY + 50)
                && (int)MouseY <  (int)(PinDialogOriginY + 370))
            {
                // Items que piden confirmacion al venderlos (joyas, armas
                // especiales, +5 o mas, y EXCELLENT).  Lista 1:1 con IDA
                // sub_4DF410 L753-766.
                //
                // El byte de excellent es PickedItemDurExtra, los 6 bits bajos.  Se
                // lee con la misma expresion que la rama de tirar-al-piso de
                // mas abajo.
                const BYTE sellExcByte = *((BYTE*)pPickedItem + 0x6b - 0x44);
                bool needConfirm =
                    (pickType >= ITEM_HELPER_ANGEL && pickType <= ITEM_HELPER_DINORANT) ||
                    pickType == ITEM_JEWEL_BLESS || pickType == ITEM_JEWEL_SOUL || pickType == ITEM_JEWEL_LIFE ||
                    pickType == ITEM_JEWEL_CREATION ||
                    (pickType >= ITEM_WING_ELF && pickType <= ITEM_WING_DARKNESS) ||
                    pickType == 19  || pickType == 170 || pickType == 146 ||
                    pickType == ITEM_JEWEL_CHAOS || pickType == 430 || pickType == 431 ||
                    (pickLevel > 4 && pickType < ITEM_WING_ELF) ||
                    ((sellExcByte & 0x3F) != 0);

                if (needConfirm) {
                    ItemActionMode = 1;
                    MultiSelectResultA = (char)0xFF;   // = -1, "waiting for response"
                    ShowCheckBox(3, 536, 151);
                    return;
                }

                // Cannot sell: pet egg variants 471-474, stat-reset book 435
                if ((pickType >= 471 && pickType <= 474) || pickType == 435) {
                    return;
                }

                // Direct sell — [C1][04][33][slot], C3 (Encrypt=1).
                ItemActionMode = 0;
                MultiSelectResultA = (char)0xFF;
                BYTE pkt[4];
                pkt[0] = 0x33;
                pkt[1] = (BYTE)SourceInvSlot;
                SendC3Packet(pkt, 2);
                return;
            }

            // Tirar al PISO un item valioso NO abre un Yes/No (ese cartel es de la TIENDA,
            // para confirmar una venta). Per IDA sub_4DF410 L950-964 el original sólo
            // muestra un mensaje rojo que lo prohíbe y NO suelta el item:
            //     UIChatLogWindow_AddText(byte_7EAA194, GlobalText[269], 2)
            // Lista de tipos 1:1 con IDA (incluye 435 y el gate de excellent).
            {
                BYTE excByte = *((BYTE*)pPickedItem + 0x6b - 0x44);  // 0x07E9136B
                bool bForbidden =
                    (pickType >= ITEM_HELPER_ANGEL && pickType <= ITEM_HELPER_DINORANT) ||
                    pickType == ITEM_JEWEL_BLESS || pickType == ITEM_JEWEL_SOUL || pickType == ITEM_JEWEL_LIFE ||
                    pickType == ITEM_JEWEL_CREATION ||
                    (pickType >= ITEM_WING_ELF && pickType <= ITEM_WING_DARKNESS) ||
                    pickType == 19  || pickType == 170 || pickType == 146 ||
                    pickType == ITEM_JEWEL_CHAOS || pickType == 430 || pickType == 431 ||
                    pickType == 435 ||
                    (pickLevel > 4 && pickType < ITEM_WING_ELF) ||
                    ((excByte & 0x3F) != 0);
                if (bForbidden) {
                    // (byte_7EAA194 en IDA es el buffer de sender; acá va vacío
                    //  como en el resto de los mensajes de sistema del archivo.)
                    UIChatLogWindow_AddText("", GlobalText[269], 2);
                    RestorePickedItemToSource();   // el item vuelve a su slot
                    return;
                }
            }

            // Guard `v144` de IDA (sub_4DF410 L966-969):
            //   v144 = 1; if (InventoryOpened && MouseX >= InventoryStartX) v144 = 0;
            // Con el inventario abierto, un click sobre su panel NUNCA tira el
            // item al suelo (la zona de abajo del grid son la barra de zen y los
            // botones). Con v144 = 0 el bloque del suelo no corre y la ejecucion cae en
            // LABEL_301: `sub_4CD3B0(1, 0)`, que devuelve el item a su celda.
            if (InventoryOpened != 0 && (int)MouseX >= (int)InventoryStartX) {
                Item_ReturnPickedItem();
                return;
            }

            // Desviación: soltar sobre el panel del BAUL o el de la CHAOS MACHINE (que van a
            // la izquierda, en PinDialogOriginX) pero fuera de sus celdas no tira al suelo.
            // En IDA no hace falta porque el drop sobre esos paneles lo consume
            // `sub_4D6470` entero (36 KB, maneja los cuatro grids Y sus zonas
            // muertas).  Nuestro port partio esa responsabilidad entre
            // `Inventory_DropItemEx` (solo las celdas) y este dispatcher, asi
            // que el hueco hay que taparlo aca, con el mismo criterio que el guard de las
            // casillas de equipo.
            if ((WarehouseOpened != 0 || ChaosMixOpened != 0)) {
                const int px = (int)MouseX, py = (int)MouseY;
                const int ox = (int)PinDialogOriginX, oy = (int)PinDialogOriginY;
                if (px >= ox && px < ox + 190 && py >= oy && py < oy + 433) {
                    // IDA L1004-1010 (baul/chaos && MouseX >= dword_7EAA0C8 ->
                    // v144 = 0) -> LABEL_301: el item vuelve a su celda.
                    Item_ReturnPickedItem();
                    return;
                }
            }

            // Plain ground drop — [C1][05][23][tileX][tileY][slot], C3.
            BYTE dx, dy;
            if (!GetHeroDropTile(&dx, &dy)) return;   // sin terreno: sigue en la mano
            BYTE pkt[4];
            pkt[0] = 0x23;
            pkt[1] = dx;   // celda bajo el cursor
            pkt[2] = dy;
            pkt[3] = (BYTE)SourceInvSlot;
            SendC3Packet(pkt, 4);
        }
    }
}

// Item_Display.cpp


extern "C" BYTE OffsetTradeItems[];
extern "C" BYTE OffsetMixItems[];
extern "C" BYTE OffsetWarehouseItems[];
extern "C" BYTE Inventory[];
extern DWORD g_PickupLatchX, g_PickupLatchY;   // Item_ClickHandler.cpp (IDA dword_83A42E0/E4)
extern "C" int dword_7EAA0C8;
extern "C" int dword_7EAA0CC;

static BYTE InventoryPoolToMoveFlag(const BYTE* poolBase) {
    if (poolBase == &OffsetTradeItems[0] || poolBase == &Inventory[0]) return 1;
    if (poolBase == &OffsetWarehouseItems[0]) return 2;
    if (poolBase == &OffsetMixItems[0]) return 3;
    return 0;
}

static void InventoryMove_SetPendingPools(BYTE* sourcePoolBase,
                                          BYTE* targetPoolBase) {
    g_ItemMoveSourcePool = sourcePoolBase;
    g_ItemMoveTargetPool = targetPoolBase;
}

// ConvertGold64 @ 0x004C3E10 (~23 lines) — formats gold with thousand separators
int __cdecl ConvertGold64(int Zen, char* Buffer) {
    if (Zen > 999999999)
        return sprintf(Buffer, "%d,%03d,%03d,%03d", Zen / 1000000000, (Zen / 1000000) % 1000, (Zen / 1000) % 1000, Zen % 1000);
    if (Zen > 999999)
        return sprintf(Buffer, "%d,%03d,%03d", Zen / 1000000, (Zen / 1000) % 1000, Zen % 1000);
    if (Zen > 999)
        return sprintf(Buffer, "%d,%03d", Zen / 1000, Zen % 1000);
    return sprintf(Buffer, "%d", Zen);
}

// ─────────────────────────────────────────────────────────────────────────────
// RenderItemName @ 0x004C9E70 — nombre flotante de un item del suelo
// ─────────────────────────────────────────────────────────────────────────────
// Port 1:1 del decompile (mu97k-src-IDA/raw/004C9E70_RenderItemName.c).  Lo
// llama sub_4CB6F0 (Target_Render): para el item bajo el cursor con Sort=0 y
// para todos los del suelo con Sort=1 mientras Alt esté activo.
//
//   o          = &Items[i][72]  → o+2 = índice de modelo (tipo + 400)
//   ItemLevel  = Items+8        → para el Zen (modelo 863) es la CANTIDAD
//   ItemOption = Items+31
//
// Zen (863): `sprintf(String, "%s %d", name, ItemLevel)` = "Zen <cantidad>".
// Los colores: IDA llena v38[2],v38[1],v38[0] y llama glColor3f(v38[0],v38[1],v38[2]).
//
// Ruido anti-tamper omitido por policy: las ramas 795 y 826 del binario están
// envueltas en lookups de hash-table (ref-count + XOR sobre la entrada de
// SkillAttribute).  Con nuestra tabla en claro el resultado es el mismo.
//
// Desviación: donde IDA hace `sprintf(String, GlobalText[N])` (una cadena de
// datos usada como formato) nosotros usamos `sprintf(String, "%s", GlobalText[N])`.
void __cdecl RenderItemName(int i, const OBJECT* object, int ItemLevel, int ItemOption, bool Sort) {
    (void)i;
    const BYTE* o = reinterpret_cast<const BYTE*>(object);

    const int v5 = ItemLevel;
    const int v6 = (ItemLevel >> 3) & 0xF;
    // DESVIACION: IDA usa CHAR String[52] y concatena con strcat sin límite.
    // Un nombre largo con nivel, skill, suerte y opción pasa de 52 bytes y
    // pisa la pila (el crash del cliente con DLL). Buffer más grande y los
    // agregados truncan en vez de desbordar.
    char  String[256];
    float v38[3];
    String[0] = '\0';
    auto AppendName = [&String](const char* text) {
        if (!text) return;
        size_t used = strlen(String);
        while (*text && used + 1 < sizeof(String)) String[used++] = *text++;
        String[used] = '\0';
    };

    gFont.SelectFont(gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_NORMAL));   // g_hFont
    const short v7 = *(short*)(o + 2);

    // &ItemAttribute[v7 - 400] — ITEM_ATTRIBUTE stride 0x40, Name en offset 0.
    // Guard defensivo (no está en IDA): ItemAttributeBase se corrompe a valores
    // chicos en algunos caminos, igual que en los guards del tooltip.
    const char* name = "";
    {
        // DESVIACION (0.97.32): un item con modelo propio no cumple
        // modelo = tipo + 400; el catálogo da el tipo de ese modelo.
        int attrIdx = gContentCatalog.GetModelItemType((int)v7);
        if (attrIdx < 0) attrIdx = (int)v7 - ITEM_MODEL_BASE;
        uintptr_t abase = ItemAttribute_Base();
        if (abase && attrIdx >= 0 && attrIdx < ITEM_MAX_EX)
            name = (const char*)(uintptr_t)(abase + (unsigned int)attrIdx * 64u);
    }

    switch (v7) {
    case 863:                                   // Zen / dinero
        Gfx::Color3f(1.0f, 0.8f, 0.1f);
        sprintf(String, "%s %d", name, v5);
        goto renderLabel;

    case 861: case 862: case 864:               // joyas
    case 799: case 870: case 830:
        gFont.SelectFont(gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_BOLD));
        Gfx::Color3f(1.0f, 0.8f, 0.1f);
        sprintf(String, "%s", name);
        goto renderLabel;

    case 865: case 866: case 867:               // Devil (Chaos) items
        gFont.SelectFont(gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_BOLD));
        Gfx::Color3f(1.0f, 0.8f, 0.1f);
        if ((v5 & 0x78) != 0) sprintf(String, "%s +%d", name, v6);
        else                  sprintf(String, "%s", name);
        goto renderLabel;
    }

    if (v7 == 859 && v6 == 7) {
        Gfx::Color3f(1.0f, 0.8f, 0.1f);
        sprintf(String, "%s", GlobalText[111]);
        goto renderLabel;
    }

    switch (v7) {
    case 860:                                   // Event item
        if (v6 == 0)      sprintf(String, "%s", GlobalText[100]);
        else if (v6 == 1) sprintf(String, "%s", GlobalText[101]);
        else if (v6 == 2) sprintf(String, "%s", GlobalText[104]);
        goto renderLabel;

    case 831:                                   // alas: prefijo por sub-tipo
        Gfx::Color3f(1.0f, 0.8f, 0.1f);
        switch (v6) {
        case 0: sprintf(String, "%s %s", GlobalText[168], name); break;
        case 1: sprintf(String, "%s %s", GlobalText[169], name); break;
        case 2: sprintf(String, "%s %s", GlobalText[167], name); break;
        case 3: sprintf(String, "%s %s", GlobalText[166], name); break;
        default: break;
        }
        goto renderLabel;

    case 951: sprintf(String, "%s", GlobalText[105]); goto renderLabel;
    case 952: sprintf(String, "%s", GlobalText[106]); goto renderLabel;
    case 953: sprintf(String, "%s", GlobalText[107]); goto renderLabel;
    case 954: sprintf(String, "%s", GlobalText[108]); goto renderLabel;
    case 955: sprintf(String, "%s", GlobalText[109]); goto renderLabel;
    case 956: sprintf(String, "%s", GlobalText[110]); goto renderLabel;
    case 957: sprintf(String, "%s +%d", GlobalText[115], v6 - 7); goto renderLabel;
    case 958:
        Gfx::Color3f(1.0f, 0.8f, 0.1f);
        sprintf(String, "%s", GlobalText[810]);
        goto renderLabel;

    case 795: {                                 // pergamino de skill
        // IDA: v45 = 8 * (5 * v6 + 150); sprintf("%s %s", &SkillAttribute[v45],
        // GlobalText[102]).  Las entradas de SkillAttribute son de 40 bytes
        // (WinMain reserva 0xA00 = 64 entradas y el anti-tamper copia de a
        // 0x28), así que el índice es 40 * (v6 + 30) y el nombre va en offset 0.
        int v45 = 8 * (5 * v6 + 150);
        const char* skillName = (const char*)((const char*)&SkillAttribute + v45);
        sprintf(String, "%s %s", skillName, GlobalText[102]);
        goto renderLabel;
    }
    }

    if (v7 != 826) {
        if (v7 == 570 || v7 == 419 || v7 == 546) {
            v38[2] = 1.0f;
            v38[1] = 0.1f;
        } else {
            if ((ItemOption & 0x3F) != 0 && (v7 < MODEL_WING_SPIRITS || v7 > MODEL_WING_DARKNESS)) {
                v38[2] = 0.5f; v38[1] = 1.0f; v38[0] = 0.1f;
                goto LABEL_118;
            }
            if (v6 < 7) {
                if ((v5 & 0x87) != 0) goto LABEL_115;
                if (v6 == 0) {
                    Gfx::Color3f(0.7f, 0.7f, 0.7f);
                    goto LABEL_119;
                }
                if (v6 < 3) {
                    v38[0] = 0.9f; v38[1] = 0.9f; v38[2] = 0.9f;
                    goto LABEL_118;
                }
                if (v6 >= 5) {
LABEL_115:
                    v38[2] = 1.0f; v38[1] = 0.7f; v38[0] = 0.4f;
                    goto LABEL_118;
                }
                v38[2] = 0.2f; v38[1] = 0.5f;
            } else {
                v38[2] = 0.1f; v38[1] = 0.8f;
            }
        }
        v38[0] = 1.0f;
LABEL_118:
        Gfx::Color3f(v38[0], v38[1], v38[2]);
        if (v6 != 0) {
            sprintf(String, "%s +%d", name, v6);
            goto LABEL_121;
        }
LABEL_119:
        sprintf(String, "%s", name);
LABEL_121:
        if ((v5 & 0x80) != 0) {
            // IDA escribe " +" (word_55A6B0) sobre el NUL y luego concatena
            // GlobalText[179] para el tipo 819; el resto usa GlobalText[176].
            if (v7 == MODEL_HELPER_DINORANT) {
                AppendName(" +");
                AppendName(GlobalText[179]);
            } else {
                AppendName(GlobalText[176]);
            }
        }
        if ((v5 & 3) != 0 || (ItemOption & 0x40) != 0) AppendName(GlobalText[177]);
        if ((v5 & 4) != 0)                             AppendName(GlobalText[178]);
        goto renderLabel;
    }

    {   // v7 == 826: piedra de invocación — nombre del monstruo + GlobalText[103]
        static const int SommonTable[6] = { 2, 7, 14, 8, 9, 41 };
        if (v6 < 6) {
            const MONSTER_SCRIPT* ms = (const MONSTER_SCRIPT*)&MonsterScript;
            int target = SommonTable[v6];
            for (int m = 0; m < MAX_MONSTER; ++m) {
                if (ms[m].Type == target) {
                    sprintf(String, "%s %s", ms[m].Name, GlobalText[103]);
                    break;
                }
            }
        }
    }

renderLabel:
    {
        int  textLen = Platform::TextLength(String);
        SIZE sz;
        gFont.MeasureText(gFont.GetTextDC(), String, textLen, &sz);
        if (Sort) {
            // Centrado sobre la posición de pantalla del item (o+0x5c / o+0x5e)
            int x = (int)*(short*)(o + 0x5c) - 640 * (sz.cx / 2) / (int)gWindow.GetWidth();
            int y = (int)*(short*)(o + 0x5e) - 15;
            RenderText(x, y, String, 0, 0, (SIZE*)3);
        } else {
            int x = (int)MouseX - 640 * (sz.cx / 2) / (int)gWindow.GetWidth();
            int y = (int)MouseY - 15;
            RenderText(x, y, String, 0, 0, (SIZE*)3);
        }
    }
}

unsigned int __stdcall Inventory_DropItemEx(int origin_x, int origin_y,
                                            BYTE* invBase, int gridW,
                                            int gridH, int slotType);

unsigned int __stdcall Inventory_DropItem(void) {
    BYTE* invBase = InventoryBasePtr;
    int gridW = 8;
    int gridH = (invBase == &OffsetMixItems[0]) ? 4 : 8;
    int originX = 0;
    int originY = 0;

    if (invBase == &OffsetInventoryItems[0]) {
        originX = InventoryStartX + 15;
        originY = InventoryStartY + 200;
    } else if (invBase == &OffsetTradeItems[0]) {
        originX = TradeInventoryStartX + 15;
        originY = TradeInventoryStartY + 270;
        gridH = 4;
    } else if (invBase == &Inventory[0]) {
        originX = TradeInventoryStartX + 15;
        originY = TradeInventoryStartY + 70;
        gridH = 4;
    } else if (invBase == &OffsetWarehouseItems[0]) {
        originX = dword_7EAA0C8 + 15;
        originY = dword_7EAA0CC + 50;
        gridH = 15;
    } else if (invBase == &OffsetMixItems[0]) {
        originX = dword_7EAA0C8 + 15;
        originY = dword_7EAA0CC + 110;
        gridH = 4;
    }

    return Inventory_DropItemEx(originX, originY, invBase, gridW, gridH, 0);
}

unsigned int __stdcall Inventory_DropItemEx(int origin_x, int origin_y,
                                            BYTE* invBase, int gridW,
                                            int gridH, int slotType) {
    bool actionTaken = false;
    bool retVal = false;   // IDA: v487
    // 0x004D6470 — Giant item drag-and-drop handler (~3011 lines decompiled).
    // Called when player releases mouse on inventory/equipment grid.
    //
    // Anti-tamper notes (all skipped in this implementation):
    //   - ~22 unreachable blocks (dead code removed by Ghidra)
    //   - ~63 phantom stack params (in_stack_00006cec..in_stack_00009d10) — fake anti-tamper,
    //     not real args. The real "params" are caller locals read via stack overlap in the
    //     original binary. Our re-implementation reads them as globals instead.
    //   - Repeated XOR key init (0x893a6de7/0x739fb2bc/0xb6fea823) + single-iteration loops
    //     around every packet byte — compiler artifact / anti-tamper padding.
    //   - Hash table operations (HashTable_Insert, AE_HashLookup, FUN_004042b0, HashTable_GetNode,
    //     Packet_DecryptByte, Packet_EncryptBuffer) interspersed around every packet send — anti-tamper
    //     hash table, skipped.
    //
    // The caller (Inventory_DropDispatch @ 0x004DF410) calls this up to 4 times per frame,
    // once for each open inventory context:
    //   1. Main inventory (OffsetInventoryItems, grid 8x8, slotType=0)
    //   2. Trade window    (TradeOpened, same grid)
    //   3. Warehouse       (WarehouseOpened, same grid)
    //   4. Chaos mix       (ChaosMixOpened + MixState, grid 8x4)
    //
    // In the original binary, context params (inventoryBase, gridWidth, gridHeight, slotType,
    // gridOffsetX, gridOffsetY) are passed via stack-frame overlap. In this reimplementation
    // we read the relevant globals directly, matching the caller's setup pattern.
    //
    // Return value: low byte used as bool success flag by caller.

    // --- Alias Ghidra globals to readable names ---
    // pPickedItem       = PickedItemData (short, type of item being dragged)
    // ItemAttribute     = ItemAttributeBase (ITEM_ATTRIBUTE*, stride 0x40)
    // OffsetInventoryItems = LegacyInventoryItems (inventory item array base)
    // OffsetWarehouseItems = LegacyWarehouseItems (warehouse item array base, char type in globals)
    // OffsetMixItems    = ChaosMixItems (chaos mix item array base)
    // MixState          = MixState (chaos mix active flag)
    // EquipmentItem     = ItemMoveInFlightFlag (equipment move in-progress guard)
    // InventoryOpened   = (extern) InventoryOpened
    // WarehouseOpened   = WarehouseOpened
    // TradeOpened       = TradeOpened
    // MouseX            = MouseX
    // MouseY            = MouseY
    // MouseLButtonPush  = MouseLButtonPush
    // AutoDropTriggerFlag      = auto-drop trigger flag
    // TargetInvSlot      = target inventory slot index
    // SourceInvSlot      = source inventory slot index (picked-from)
    // PickedItemLevel      = picked item level (Level)
    // PickedItemOptionByte      = picked item durability/option byte
    // PickedItemDurExtra      = picked item extra dur byte
    // InventoryBasePtr      = current inventory context pointer
    // LegacyInventoryLevels      = inventory item level array (offset +4 from base)
    // EnableUse         = EnableUse (extern EnableUse)


    short pickedType = *(short*)PickedItemData;
    ITEM_ATTRIBUTE* pAttr = (ITEM_ATTRIBUTE*)ItemAttributeBase;
    if (!pAttr || pickedType < 0) return 0;
    int itemWidth  = (int)pAttr[pickedType].Width;
    int itemHeight = (int)pAttr[pickedType].Height;
    if (itemWidth <= 0 || itemHeight <= 0) return 0;

    // Use the args directly.
    BYTE* sourceInvBase = InventoryBasePtr;
    BYTE  sourceMoveFlag = InventoryPoolToMoveFlag(sourceInvBase);
    BYTE  targetMoveFlag = InventoryPoolToMoveFlag(invBase);
    int   gridWidth  = gridW;
    int   gridHeight = gridH;

    // No escribir InventoryBasePtr acá: IDA sub_4D6470 SOLO LEE dword_7EA9800 (los
    // unicos writers son sub_4D23B0 L798/L1401 y Player_InputTick L711, todos en
    // el PICKUP). Es el pool de ORIGEN del item agarrado, y el dispatcher
    // sub_4DF410 llama a esta funcion hasta 4 veces por frame (main inv, trade,
    // baul, mix): pisarlo cambiaría el SourceFlag que se manda al server.

    // ── Mouse-to-grid conversion (per IDA L595-597) ─────────────────────────
    //   gridX = (MouseX - origin_x) * 0.05 - itemW * 0.5 + 0.5  →  __ftol
    //   gridY = (MouseY - origin_y) * 0.05 - itemH * 0.5 + 0.5
    // The 0.05 factor = 1/20 (cells are 20 px wide). The half-width offset
    // centers the multi-cell footprint on the cursor.
    int mouseGridX = (int)(((double)((int)MouseX - origin_x)) * 0.05
                            - (double)itemWidth  * 0.5 + 0.5);
    int mouseGridY = (int)(((double)((int)MouseY - origin_y)) * 0.05
                            - (double)itemHeight * 0.5 + 0.5);

    // Bounds check: negative grid coords = outside the grid (mouse left/up
    // of origin).
    if (mouseGridX < 0 || mouseGridY < 0) {
        return 0;
    }

    bool cursorInsideGrid = (mouseGridX < gridWidth && mouseGridY < gridHeight);
    bool footprintInsideGrid = cursorInsideGrid &&
        mouseGridX + itemWidth <= gridWidth && mouseGridY + itemHeight <= gridHeight;

    // (Pool aliases declared at file scope above.)
    // --- Check if target is MixItems with MixState active ---
    bool spaceFree = false;
    if ((BYTE*)invBase == &OffsetMixItems[0] && MixState != 0) {
        // IDA sub_4D6470 L601-604: con MixState != 0 la grilla del Chaos se
        // trata como SIN lugar (`v487 = 0`).  Despues de un mix MixState queda
        // en >= 2 (ReceiveMix) hasta reabrir la maquina.  El port la daba por
        // libre, y eso ademas disparaba el aviso de la rama "no libre" de abajo
        // en cada drop.
        spaceFree = false;
    } else {
        // Call CheckInventorySpace to validate placement.
        // Recibe SCREEN OFFSETS (origin_x, origin_y), no grid coords: hace la
        // conversión mouseX-p1 → pixel relativo → grid internamente.
        unsigned long long result = CheckInventorySpace(
            origin_x, origin_y,
            (unsigned short*)invBase,
            gridWidth, gridHeight
        );
        spaceFree = (char)result != 0;
    }

    // --- Mark grid cells with color state ---
    // Iterate over the item's width x height footprint
    int endY = mouseGridY + itemHeight;
    int endX = mouseGridX + itemWidth;
    for (int gy = mouseGridY; gy < endY; gy++) {
        for (int gx = mouseGridX; gx < endX; gx++) {
            if (gx >= 0 && gy >= 0 && gx < gridWidth && gy < gridHeight) {
                int cellIdx = gy * gridWidth + gx;
                BYTE* cellBase = (BYTE*)(invBase + cellIdx * 0x44);  // stride 0x22 words = 0x44 bytes
                // IDA sub_4D6470 L630-642:
                //   entra                     -> 2 (azul, InventoryColor)
                //   no entra, jewel 461/462/464 -> 4 (verde: se aplica al item)
                //   no entra                  -> 3 (rojo)
                if (spaceFree) {
                    cellBase[0x40] = 2;
                } else if (pickedType == ITEM_JEWEL_BLESS || pickedType == ITEM_JEWEL_SOUL || pickedType == ITEM_JEWEL_LIFE) {
                    cellBase[0x40] = 4;
                } else {
                    cellBase[0x40] = 3;
                }
            }
        }
    }

    // --- Check for mouse click to confirm drop ---
    if (AutoDropTriggerFlag == '\0' && MouseLButtonPush == 0) {
        // Sin click ni auto-drop: solo la vista previa.  IDA L661: return v487.
        return spaceFree ? 1u : 0u;
    }

    // === MOUSE BUTTON PRESSED OR AUTO-DROP: Execute the drop ===

    if (!spaceFree) {
        // --- Space check failed: target slot is occupied ───────────────────
        // (Currency stacking / "can't place" UI message only.)
        // Check for currency item stacking on existing inventory item
        bool canStack = false;
        if (cursorInsideGrid
            && (pickedType == ITEM_JEWEL_BLESS || pickedType == ITEM_JEWEL_SOUL || pickedType == ITEM_JEWEL_LIFE)
            && slotType == 0 && InventoryOpened != 0)
        {
            int targetSlot = mouseGridY * gridWidth + mouseGridX;
            // 0.97.20: un agregado acepta joyas como el vanilla que imita.
            short targetType = (short)ItemBehaviorType(*(short*)(invBase + targetSlot * 0x44));
            int targetLevel = *(int*)(invBase + targetSlot * 0x44 + 4) >> 3 & 0xf;
            bool validTarget = (targetType < 0x187);

            // Jewels 0x87 / 0x8f cannot receive upgrade
            if (targetType == 0x87 || targetType == 0x8f) {
                validTarget = false;
            }
            // IDA L5836-5848: desde aca `v487 = v400`, o sea la funcion devuelve
            // si el item destino admite la jewel, AUNQUE despues no se mande
            // nada (tope de nivel, cooldown, baul/trade abiertos).  Con 1 el
            // dispatcher no sigue a la rama de tirar al suelo.
            retVal = validTarget;

            // Level cap per currency type
            if (pickedType == ITEM_JEWEL_BLESS && targetLevel > 5) {
                // Jewel of Bless: max +5
                canStack = false;
                goto drop_done;
            }
            if (pickedType == ITEM_JEWEL_SOUL && targetLevel > 8) {
                // Jewel of Soul: max +8
                canStack = false;
                goto drop_done;
            }

            if (validTarget) {
                // Record which slot the currency is being applied to
                TargetInvSlot = (DWORD)(
                    (DWORD)*(invBase + targetSlot * 0x44 + 0x3f) * gridWidth + 0xc
                    + (DWORD)*(invBase + targetSlot * 0x44 + 0x3e)
                );

                // Con el baul o el trade abiertos no se puede aplicar la
                // jewel: IDA salta a LABEL_807, que muestra el mensaje. Por eso
                // `canStack` queda en false en esos dos casos.
                if (WarehouseOpened != '\0' || TradeOpened != '\0') {
                    // IDA LABEL_807: jewel sobre un item con el baul o el trade
                    // abiertos.  Es el UNICO sitio de sub_4D6470 que muestra
                    // GlobalText[474]; el resto de la rama "no libre" sale en
                    // silencio (LABEL_808).
                    UIChatLogWindow_AddText((const char*)&InventoryDropErrorText, GlobalText[474], 2);
                } else {
                    // Aplicar una jewel es 0x26 PMSG_ITEM_USE_RECV, como IDA (sub_4D6470
                    // L5919-5931), no 0x24 (mover): dispara CharacterUseJewelOfBles/Soul/Life en
                    // el server, que contesta con GCItemDeleteSend + GCItemModifySend (F3/14).
                    //
                    //   struct PMSG_ITEM_USE_RECV {   // ItemManager.h:49
                    //       PBMSG_HEAD header;        // C1 : 5 : 0x26
                    //       BYTE SourceSlot;          // +3
                    //       BYTE TargetSlot;          // +4
                    //   };
                    //
                    // Va por gNetwork.Send porque HackPacketCheck.txt da
                    // Encrypt=1 para el indice 38 -> el frame final tiene que
                    // ser C3 con serial. El 0xC1 que arma IDA es el texto plano
                    // previo al encriptador, no el frame que viaja.
                    if ((int)EnableUse < 1) {
                        // IDA: `if (EnableUse > 0) goto LABEL_808;` — durante el
                        // cooldown NO se manda nada.
                        EnableUse = 10;

                        BYTE pkt[8];
                        memset(pkt, 0, sizeof(pkt));
                        pkt[0] = 0xC1;
                        pkt[1] = 5;                          // lo pisa el serial
                        pkt[2] = 0x26;                       // ItemUse
                        pkt[3] = (BYTE)(int)SourceInvSlot;    // SourceSlot (la jewel)
                        pkt[4] = (BYTE)(int)TargetInvSlot;    // TargetSlot (el item)
                        gNetwork.Send(pkt, 5);
                        actionTaken = true;

                        // Sonido segun el item de origen (IDA LABEL_802).
                        short sndItem = *(short*)((char*)OffsetInventoryItems + ((int)SourceInvSlot - 0xc) * 0x44);
                        if (sndItem == 0x1c0) {
                            PlayBuffer(0x21, 0, 0);
                        } else if (sndItem > 0x1c0 && sndItem < 0x1ca) {
                            PlayBuffer(0x20, 0, 0);
                        }
                    }
                    canStack = true;
                }
            }
        }
        // (Aca se imprimia GlobalText[474] para CUALQUIER drop sin lugar, en
        //  todos los grids que llama el dispatcher en el mismo click.  IDA
        //  sale en silencio: ver LABEL_807 arriba.)
        (void)canStack;
        goto drop_done;
    }

    // === Hay lugar: IDA sub_4D6470 L663-2673 + L2675-5345 ===
    // La funcion devuelve v487 (= hay lugar) en LABEL_808 aunque no se mande
    // nada: guard de EquipmentItem, InventoryOpened en 0 o tipos 471..474.
    // Con 0 el dispatcher sub_4DF410 seguia a la rama de tirar al suelo.
    retVal = true;

    if (slotType == 0 && InventoryOpened != 0) {
        // Destino = inventario principal.  IDA ramifica por el pool de ORIGEN
        // (InventoryBasePtr), no por el destino: el port ramificaba por invBase,
        // que con slotType 0 siempre es OffsetInventoryItems, asi que la rama
        // del password del baul estaba muerta y las comprobaciones de celda
        // propia/apilado corrian tambien para items que venian del baul.
        TargetInvSlot = (DWORD)(mouseGridY * gridWidth + 0xc + mouseGridX);

        if (sourceInvBase == &OffsetInventoryItems[0]) {
            // IDA L669-692
            bool isDifferentSlot = (SourceInvSlot != TargetInvSlot);          // v21
            int targetOffset = ((int)TargetInvSlot - 0xc) * 0x44;
            short targetType = *(short*)((char*)OffsetInventoryItems + targetOffset);   // v24
            bool sendIt = false;
            if (pickedType == targetType) {
                if (pickedType >= 448 && pickedType <= 456 && targetType >= 448 && targetType <= 456)
                    isDifferentSlot = true;
                // Pociones 135/143 del mismo nivel (Level entero, sin shift):
                // se mandan aunque sea la misma celda.
                if ((pickedType == 135 || pickedType == 143)
                    && (targetType == 135 || targetType == 143)
                    && (int)PickedItemLevel == *(int*)((char*)OffsetInventoryItems + targetOffset + 4))
                    sendIt = true;
            }
            if (!sendIt && !isDifferentSlot) {
                // LABEL_42: misma celda -> sub_4CD3B0 devuelve el item.
                Item_ReturnPickedItem();
                goto drop_done;
            }
        } else if (sourceInvBase == &OffsetWarehouseItems[0]) {
            // IDA L1186-1220: sacar del baul con el candado puesto pide el PIN.
            if (StoragePinOkFlag != '\0' && ShopItemSelectionC == '\0') {
                EquipTargetSlot = TargetInvSlot;
                ShopContextB = SourceInvSlot;
                ShopContextA = 2;
                ShopContextC = 0;
                short* shuffleArr = (short*)&PinShuffleDigits;
                for (short i = 0; i < 10; i++)
                    shuffleArr[i] = i;
                for (int n = 0; n < 20; n++) {
                    int a = rand() % 10;
                    int b = rand() % 10;
                    if (a != b) {
                        shuffleArr[a] ^= shuffleArr[b];
                        shuffleArr[b] ^= shuffleArr[a];
                        shuffleArr[a] ^= shuffleArr[b];
                    }
                }
                PinInputModeState = 1;
                memset(PinBytesPart0Bits, 0, sizeof(PinBytesPart0Bits));
                PinBytes4to7 = 0;
                PinBytes8to9 = 0;
                PinByte10 = 0;
                goto drop_done;
            }
        }
        // Origen inventario / baul / Chaos / trade: mismo 0x24 con destino 0.
        // (El m_nMyTradeWait = 150 de LABEL_288 lo aplica el helper de envio.)
        if (ItemMoveInFlightFlag != '\0') goto drop_done;
        ItemMoveInFlightFlag = '\x01';
        InventoryMove_SetPendingPools(sourceInvBase, invBase);
        SendRequestEquipmentItem(sourceMoveFlag, (int)SourceInvSlot,
            (ITEM*)PickedItemData, targetMoveFlag, (int)TargetInvSlot);
        actionTaken = true;
        goto drop_done;
    }

    // IDA L2671: los tipos 471..474 no se sueltan fuera del inventario.
    if (pickedType >= 471 && pickedType <= 474) goto drop_done;

    // Destinos trade (1), baul (2) y Chaos (3): la celda es sin el +12.
    if (slotType != 1 && slotType != 2 && slotType != 3) goto drop_done;
    TargetInvSlot = (DWORD)(mouseGridY * gridWidth + mouseGridX);

    if (slotType == 1 && sourceInvBase == &OffsetInventoryItems[0]) {
        // IDA L5158-5163: del inventario al trade primero se retira la
        // confirmacion propia (0x3C con 0), ANTES del guard de EquipmentItem.
        m_bMyConfirm = 0;                               // m_bMyConfirm
        BYTE unconfirm[4] = { 0xC1, 0x04, 0x3C, 0x00 };
        gNetwork.Send(unconfirm, 4);
    }

    if (ItemMoveInFlightFlag != '\0') goto drop_done;
    ItemMoveInFlightFlag = '\x01';
    InventoryMove_SetPendingPools(sourceInvBase, invBase);
    SendRequestEquipmentItem(sourceMoveFlag, (int)SourceInvSlot,
        (ITEM*)PickedItemData, targetMoveFlag, (int)TargetInvSlot);
    actionTaken = true;

drop_done:
    // IDA sub_4D6470 LABEL_808: el quick-move del click derecho (sub_4D23B0
    // L1401-1438) mueve el mouse a un hueco libre del baul y prende
    // AutoDropTriggerFlag para que este drop se haga solo.  Al terminar, el original
    // devuelve el cursor a donde estaba y apaga el flag.  Sin esto el flag
    // quedaba prendido y los drops siguientes se disparaban solos.
    if (AutoDropTriggerFlag) {
        MouseX = g_PickupLatchX;
        MouseY = g_PickupLatchY;
    }
    AutoDropTriggerFlag = 0;
    (void)actionTaken;
    return retVal ? 1u : 0u;
}

// Item_Durability.cpp


extern void __cdecl operator_delete(void* ptr);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif

// IDA Hex-Rays intrinsic shims.
#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif


// IDA: FUN_004C45C0
// Port FIEL del IDA decompile (raw 0x4C45C0):
//   1. base = p->Durability  (BYTE @ +41 dentro de ITEM_ATTRIBUTE)
//   2. Si type 160..191, base = p->MagicDurability (BYTE @ +42)
//   3. Level bonus: +1 si Level<4, +2 si <9, +3 si =9, +4 si >=10 (per-level loop)
//   4. Si Option1 & 0x3F != 0 (excellent options), excluyendo types 19/146/170/387-390:
//      result += 15
unsigned int __cdecl Item_CalculateMaxDurability(void* item, ITEM_ATTRIBUTE* attr, int Level)
{
    // Valida que attr pertenezca a la tabla cargada antes de leer sus campos.
    // También conserva la validación existente de `item`.
    if (!ItemAttribute_IsRow(reinterpret_cast<uintptr_t>(attr)))
        return 255;
    if (item == nullptr || (uintptr_t)item < 0x100000) return 255;
    ITEM* ip          = (ITEM*)item;
    ITEM_ATTRIBUTE* p = attr;

    // Base durability per type (Magic items 160..191 use MagicDurability)
    unsigned int result = (unsigned int)(unsigned char)p->Durability;
    // 0.97.20: los rangos (alas, etc.) van por el comportamiento; los datos
    // salen de attrBase, la fila propia del item.
    short Type = (short)ItemBehaviorType(ip->Type);
    if (Type >= ITEM_STAFF_BASE && Type < ITEM_SHIELD_BASE) {
        result = (unsigned int)(unsigned char)p->MagicDurability;
    }

    // Level bonus per upgrade tier
    for (int i = 0; i < Level; ++i) {
        if (i < 4)        result += 1;
        else if (i < 9)   result += 2;
        else if (i < 10)  result += 3;
        else              result += 4;
    }

    // Excellent option bonus (+15) — exclude wings/special types.
    BYTE Option1 = (BYTE)ip->Option1;
    if ((Option1 & 0x3F) != 0 &&
        (Type < ITEM_WING_SPIRITS || Type > ITEM_WING_DARKNESS) &&
        Type != 19 && Type != 146 && Type != 170)
    {
        result += 15;
    }

    return result & 0xFFFF;
}

// IDA: FUN_0047C690
//
// Calcula precio gold del item considerando type/level/
// durabilidad/options. Si sellMode!=0 aplica reducción ×1/3 y penalty por durab.
//
// Caso especial #135 = Wings stage 1 / #143 = Wings stage 2 (jewel pricing).
// Cases 461/462/464/470/430/431/419/432-434/465-467/469/457/468 = jewels y sets.
// Constantes derivadas del binario original (`&unk_xxxxxx` en IDA = direcciones
// usadas como valores enteros — comprobado: 0x895440 = 9_000_000, etc.).
int __cdecl ItemValue_MuEmu(void* item, int goldType);
unsigned int __cdecl ConvertRepairGold_MuEmu(int Gold, int Durability, int MaxDurability, short Type, char* Text);

// Con el server MuEmu los precios salen de su formula (ver Item/Item_ServerValue.cpp).
int __cdecl Item_CalculateValue(void* item_v, int a2)
{
    return ItemValue_MuEmu(item_v, a2);
}

// Port de IDA, sin uso mientras el server sea MuEmu.
int __cdecl ItemValue_Vanilla(void* item_v, int a2)
{
    // Defensivo (igual que CalcMaxDurability/RenderItemInfo): si ItemAttributeBase está
    // en 0, `ItemAttributeBase + type * 0x40` da un valor pequeño; se devuelve 0.
    if (!item_v || (uintptr_t)item_v < 0x100000) return 0;
    if (!ItemAttribute_Base())
        return 0;

    BYTE* a1 = static_cast<BYTE*>(item_v);
    int v5 = 0;
    int v34 = 0;

    short v3 = *(short*)a1;
    if ((unsigned short)v3 == 0xFFFF) return 0;
    // Bound type to ItemAttribute table size (1024).
    if (v3 < 0 || (unsigned short)v3 >= ITEM_MAX_EX) return 0;

    ITEM_ATTRIBUTE* p = (ITEM_ATTRIBUTE*)(ItemAttributeBase + (unsigned short)v3 * 0x40);
    int Money = p->Money;
    if (Money) {
        if (a2) Money /= 3;
        if (Money >= 1000) return 100 * (Money / 100);
        if (Money >= 100)  return 10  * (Money / 10);
        return Money;
    }

    int Level = (AsItem(a1)->Level >> 3) & 0xF;
    char v7 = 0;
    int v8 = (int)v3 / 32;
    int v26 = AsItem(a1)->SpecialNum;

    if (v26) {
        for (int v9 = 0; v9 < v26; v9++) {
            unsigned char v10 = *(unsigned char*)(a1 + v9 + 37);
            if (v10 >= 0x42 && v10 <= 0x4F) v7 = 1;
        }
    }

    int v11 = 3 * Level + p->Level;
    if (v7) v11 += 25;

    short v12 = *(short*)a1;
    int v13 = 0;
    BYTE Durability = 0;

    if (v12 == 135) {
        if (Level == 0)      { v13 = 100;  Durability = p->Durability; }
        else if (Level == 1) { v13 = 1400; Durability = p->Durability; }
        else if (Level == 2) { v13 = 2200; Durability = p->Durability; }
        else                 { v13 = a2;   Durability = p->Durability; }
        goto LABEL_36;
    }

    if (v12 != 143) {
        bool handled = true;
        switch (v12) {
            case ITEM_JEWEL_BLESS: v5 = 9000000;  goto LABEL_147;   // 0x895440
            case ITEM_JEWEL_SOUL: v5 = 6000000;  goto LABEL_147;   // 0x5B8D80
            case ITEM_JEWEL_CHAOS: v5 = 810000;   goto LABEL_147;
            case ITEM_JEWEL_LIFE: v5 = 45000000; goto LABEL_147;   // 0x2AEA540
            case ITEM_JEWEL_CREATION: v5 = 36000000; goto LABEL_147;   // 0x2255100
            case 430: v5 = 180000;   goto LABEL_147;
            case ITEM_HELPER_DINORANT: {
                v5 = 960000;
                v34 = 960000;
                if (v26) {
                    for (int v15 = 0; v15 < v26; v15++) {
                        unsigned char v16 = *(unsigned char*)(a1 + v15 + 37);
                        if (v16 == 77 || (v16 > 0x52 && v16 <= 0x54)) v5 += 300000;
                    }
                    goto LABEL_147;
                }
                goto LABEL_148;
            }
            case 431: v5 = 33000000; goto LABEL_147;   // 0x1F78A40
            case 432: case 433: {
                int v17;
                switch (Level) {
                    case 1: v17 = 5000;  break;
                    case 2: v17 = 7000;  break;
                    case 3: v17 = 10000; break;
                    case 4: v17 = 13000; break;
                    case 5: v17 = 16000; break;
                    case 6: v17 = 20000; break;
                    default: v17 = 0;    break;
                }
                v5 = 3 * v17;
                goto LABEL_147;
            }
            case 434: {
                int v17 = 4000 * (5 * Level + 45);
                if (Level == 1) v17 = 50000;
                v5 = 3 * v17;
                goto LABEL_147;
            }
            case 469:
                if (Level == 1) { v5 = 9000; goto LABEL_147; }
                goto LABEL_148;
            case 465: case 466: {
                int tab[5] = { 30000, 15000, 30000, 21000, 45000 };
                int idx = Level < 0 ? 0 : (Level >= 4 ? 4 : Level);
                v5 = tab[idx];
                goto LABEL_147;
            }
            case 467: {
                int tab[5] = { 120000, 60000, 120000, 84000, 180000 };
                int idx = Level < 0 ? 0 : (Level >= 4 ? 4 : Level);
                v5 = tab[idx];
                goto LABEL_147;
            }
            default: handled = false; break;
        }

        if (!handled) {
            if (v12 == 457 && Level == 1) { v5 = 1000; goto LABEL_147; }
            if (v12 == 468)               { v5 = 900;  goto LABEL_147; }

            if (p->Value) {
                v5 = 10 * (int)p->Value * (int)p->Value / 12;
                v34 = v5;
                if (v3 < 448 || v3 > 456) goto LABEL_148;
                v5 *= AsItem(a1)->Durability;   // durability multiplier (Excellent ancient)
                goto LABEL_147;
            }
        }

        if (v8 == 12) {
            if (v3 <= ITEM_WING_DARKNESS) goto LABEL_94;
        } else if (v8 != 13 && v8 != 15) {
            goto LABEL_94;
        }

        // IDA L437-452: anillos, colgantes, alas >390 y los grupos 13/15.
        v5 = v11 * v11 * v11 + 100;
        v34 = v5;
        if (v26) {
            for (int v24 = 0; v24 < v26; v24++) {
                if (*(unsigned char*)(a1 + v24 + 37) == 65)
                    v5 *= *(unsigned char*)(v24 + a1 + 45) + 1;
            }
            goto LABEL_147;
        }
        goto LABEL_148;

LABEL_94:
        switch (Level) {
            case 5:  v11 += 4;   break;
            case 6:  v11 += 10;  break;
            case 7:  v11 += 25;  break;
            case 8:  v11 += 45;  break;
            case 9:  v11 += 65;  break;
            case 10: v11 += 95;  break;
            case 11: v11 += 135; break;
            default: break;
        }

        if (v8 == 12 && v3 <= ITEM_WING_DARKNESS) {
            // Staff/Magic-class: (constant 40_000_000 base) + 11 * v11^2 * (v11+40)
            v5 = 40000000 + 11 * v11 * v11 * (v11 + 40);
        } else {
            v5 = v11 * v11 * (v11 + 40) / 8 + 100;
            v34 = v5;
            if (v8 < 0 || v8 > 6 || p->TwoHand) {
                goto LABEL_110;
            }
            v5 = 80 * v5 / 100;
        }
        v34 = v5;

LABEL_110:
        if (v26) {
            int v21 = 0;
            do {
                unsigned char opt = *(unsigned char*)(a1 + v21 + 37);
                double v22 = 0.0;
                bool didMul = false;
                bool didAdd = false;

                switch (opt) {
                case 0x12: case 0x13: case 0x14: case 0x15:
                case 0x16: case 0x17: case 0x18: case 0x38:
                    v22 = (double)v34 * 1.5;
                    didAdd = true;
                    break;

                case 0x3C: case 0x3D: case 0x3F: case 0x41:
                    if (v8 == 12 && v3 <= ITEM_WING_DARKNESS) {
                        int v23 = *(unsigned char*)(v21 + a1 + 45);
                        if (opt == 0x41) v23 *= 4;
                        switch (v23) {
                            case 4:  v22 = (double)v34 * 0.30000001; didAdd = true; break;
                            case 8:  v22 = (double)v34 * 0.60000002; didAdd = true; break;
                            case 12: v22 = (double)v34;              didAdd = true; break;
                            case 16: v22 = (double)v34 + (double)v34;didAdd = true; break;
                            default: break;
                        }
                    } else {
                        switch (*(unsigned char*)(v21 + a1 + 45)) {
                            case 4:  v22 = (double)v34 * 0.60000002; didAdd = true; break;
                            case 8:  v22 = (double)v34 * 1.4;        didAdd = true; break;
                            case 12: v22 = (double)v34 * 2.8;        didAdd = true; break;
                            case 16: v22 = (double)v34 * 5.5999999;  didAdd = true; break;
                            default: break;
                        }
                    }
                    break;

                case 0x3E:
                    switch (*(unsigned char*)(v21 + a1 + 45)) {
                        case 5:  v22 = (double)v34 * 0.60000002; didAdd = true; break;
                        case 10: v22 = (double)v34 * 1.4;        didAdd = true; break;
                        case 15: v22 = (double)v34 * 2.8;        didAdd = true; break;
                        case 20: v22 = (double)v34 * 5.5999999;  didAdd = true; break;
                        default: break;
                    }
                    break;

                case 0x40: case 0x50: case 0x51: case 0x52:
                case 0x53: case 0x54:
                    v22 = (double)v34 * 0.25;
                    didAdd = true;
                    break;

                case 0x42: case 0x43: case 0x44: case 0x45:
                case 0x46: case 0x47: case 0x48: case 0x49:
                case 0x4A: case 0x4B: case 0x4C: case 0x4D:
                case 0x4E: case 0x4F: case 0x5A:
                    v5 *= 2;
                    v34 = v5;
                    didMul = true;
                    break;
                default: break;
                }
                if (didAdd) {
                    v5 += (int)(long long)v22;
                    v34 = v5;
                }
                (void)didMul;
                v21++;
            } while (v21 < v26);
        }
        goto LABEL_148;
    }

    // v12 == 143 path
    if (Level == 0)        v13 = 70;
    else if (Level == 1)   v13 = 1200;
    else if (Level == 2)   v13 = 2000;
    else                   v13 = a2;
    Durability = p->Durability;

LABEL_36:
    if (Durability) {
        v5 = v13 * (int)AsItem(a1)->Durability / Durability;
LABEL_147:
        v34 = v5;
    }

LABEL_148:
    if (a2) {
        v5 /= 3;
        v34 = v5;
    }

    short v25 = *(short*)a1;
    if ((v3 < ITEM_HELPER_ANGEL || v25 > ITEM_HELPER_DINORANT)
        && v25 != 426
        && v25 != 135
        && v25 != 143
        && v25 < 448
        && (v25 < 391 || v25 > 403)
        && (v25 < 430 || v25 > 435)
        && a2 == 1)
    {
        unsigned int maxDur = Item_CalculateMaxDurability((void*)a1, (ITEM_ATTRIBUTE*)(ItemAttributeBase + (unsigned short)v25 * 0x40), Level) & 0xffff;
        double penalty = (1.0 - (double)AsItem(a1)->Durability / (double)maxDur)
                       * (double)v34 * -0.60000002;
        v5 += (int)(long long)penalty;
    }
    if (v5 >= 1000) return 100 * (v5 / 100);
    if (v5 >= 100)  return 10  * (v5 / 10);
    return v5;
}

// IDA: FUN_004C3EF0
//
// Calcula gold de reparación: sqrt(sqrt(Gold)) * sqrt(Gold) * 3 *
// (1 - dur/maxDur) + 1, con bonus 1.4× si rota, +5% si RepairEnable, redondeo
// a múltiplos de 100/10, y formato "1,234,567" en Text. Devuelve gold final.
unsigned int __cdecl Item_CalculateRepairCost(int Gold, int Durability, int MaxDurability, short Type, char* Text)
{
    return ConvertRepairGold_MuEmu(Gold, Durability, MaxDurability, Type, Text);
}

// Port de IDA, sin uso mientras el server sea MuEmu.
unsigned int __cdecl ConvertRepairGold_Vanilla(int Gold, int Durability, int MaxDurability, short Type, char* Text)
{
    (void)Type;
    if (!Text) {
        Text = (char*)"";
    }
    double dGold = (double)Gold;
    double v6 = 1.0 - (double)Durability / (double)MaxDurability;
    float Golda_f = (float)v6;

    double v8;
    if (v6 <= 0.0) {
        v8 = 0.0;
    } else {
        double v7 = sqrt(dGold);
        v8 = sqrt(v7) * v7 * 3.0 * (double)Golda_f + 1.0;
        if (Durability <= 0) v8 *= 1.4;
    }

    // RepairEnable byte (treated as 0/1 multiplier). El símbolo no está
    // mapeado en mu97k-src todavía → asumimos 0 (no extra tax).
    double withTax = 0.0 * v8 * 0.050000001 + v8;
    int v9 = (int)(long long)withTax;
    int v10 = v9;
    if (v9 < 1000) {
        if (v9 >= 100) v10 = 10 * (v9 / 10);
    } else {
        v10 = 100 * (v9 / 100);
    }

    if (v10 < 1000000000) {
        if (v10 < 1000000) {
            int v12 = v10 % 1000;
            if (v10 < 1000) {
                crt_sprintf(Text, "%d", v12);
            } else {
                crt_sprintf(Text, "%d,%03d", v10 % 1000000 / 1000, v12);
            }
        } else {
            crt_sprintf(Text, "%d,%03d,%03d",
                        v10 % 1000000000 / 1000000,
                        v10 % 1000000 / 1000,
                        v10 % 1000);
        }
    } else {
        crt_sprintf(Text, "%d,%03d,%03d,%03d",
                    v10 / 1000000000,
                    v10 % 1000000000 / 1000000,
                    v10 % 1000000 / 1000,
                    v10 % 1000);
    }
    return (unsigned int)v10;
}

// IDA: FUN_004C4080
// Scans equipped items (+0x218, stride 0x44, 12 slots) and extra items (LegacyInventoryItems, 8 slots).
// For each occupied slot with curDur < maxDur, calls CalcMaxDurability + AppendDurabilityLine.
// Accumulates repair-count into RepairGoldTotal.
void __cdecl Item_RecalculateRepairCost(void)
{
    // (HashTable obfuscation unlock block skipped)
    RepairGoldTotal = 0;

    // Iterate 12 equipped item slots (base + 0x218, stride 0x44, total 0x330 bytes)
    for (int iVar7 = 0; iVar7 < 0x330; iVar7 += 0x44) {
        short *psVar12 = reinterpret_cast<short *>(static_cast<BYTE *>(CharacterMachinePtr) + 0x218 + iVar7);
        short itemType = *psVar12;
        if (itemType != -1 && *(int *)((char *)psVar12 + 0x38) != 0) {
            unsigned int maxDur = Item_CalculateMaxDurability(psVar12, (ITEM_ATTRIBUTE*)(ItemAttributeBase + (int)itemType * 0x40),
                                               (*(int *)(psVar12 + 2) >> 3) & 0xf);
            unsigned int curDur = (unsigned int)*(unsigned char *)((char *)psVar12 + 0x1a);
            unsigned int uVar8  = (unsigned int)itemType;
            maxDur &= 0xffff;
            // Skip ring/wingtype/etc equipment IDs that don't degrade
            // IDA:
            //   gold = ItemValue(item, 2);
            //   RepairGoldTotal += ConvertRepairGold(gold, dur, maxDur, type, buf);
            const int kind = ItemBehaviorType(itemType);    // 0.97.20
            if ((kind < ITEM_HELPER_ANGEL || kind > ITEM_HELPER_DINORANT) &&
                kind != 426 && kind != 135 && kind != 143 &&
                kind < ITEM_POTION_BASE &&
                (kind < 391 || kind > 403) &&
                (kind < 430 || kind > 435) &&
                curDur < maxDur) {
                char local_68[104]; // buffer for text
                int gold = Item_CalculateValue((void*)psVar12, 2);
                unsigned int repairGold = Item_CalculateRepairCost(gold, (int)curDur, (int)maxDur, itemType, local_68);
                RepairGoldTotal += (int)repairGold;
                (void)uVar8;
            }
        }
    }

    // IDA sub_4C4080: segundo bucle sobre el grid del inventario,
    // OffsetInventoryItems .. 0x7EA9510 = 64 celdas de 0x44 (8x8), filtrando
    // por Key.
    short *psVar12 = (short *)OffsetInventoryItems;
    for (int i = 0; i < 64; i++, psVar12 += 0x22) {
        if (*(int *)((char *)psVar12 + 0x38) != 0) {
            short itemType = *psVar12;
            unsigned int maxDur = Item_CalculateMaxDurability(psVar12, (ITEM_ATTRIBUTE*)(ItemAttributeBase + (int)itemType * 0x40),
                                               (*(int *)(psVar12 + 2) >> 3) & 0xf);
            unsigned int curDur = (unsigned int)*(unsigned char *)((char *)psVar12 + 0x1a);
            unsigned int uVar8  = (unsigned int)itemType;
            maxDur &= 0xffff;
            const int kind = ItemBehaviorType(itemType);    // 0.97.20
            if ((kind < ITEM_HELPER_ANGEL || kind > ITEM_HELPER_DINORANT) &&
                kind != 426 && kind != 135 && kind != 143 &&
                kind < ITEM_POTION_BASE &&
                (kind < 391 || kind > 403) &&
                (kind < 430 || kind > 435) &&
                curDur < maxDur) {
                char local_68[104];
                int gold = Item_CalculateValue((void*)psVar12, 2);
                unsigned int repairGold = Item_CalculateRepairCost(gold, (int)curDur, (int)maxDur, itemType, local_68);
                RepairGoldTotal += (int)repairGold;
                (void)uVar8;
            }
        }
    }
    // (Second HashTable ref-decrement + unaff_EBP block skipped — anti-tamper)
}

// Item_Equip.cpp
// IDA: Item_Equip @ 0x00483B30 (7193 bytes) — char __cdecl Item_Equip(DWORD o, int a2).
// El nombre historico engania: NO es una operacion de UI de inventario. Es el
// ejecutor de skills que Attack (0x0049CBF0 L1426) invoca por cada mano
// equipada, y devuelve si consumio el tick de ataque.
//   o  (nuestro `character`) = CHARACTER* del heroe.
//   a2 (nuestro `object`)    = ITEM* equipado (CharacterMachine + 536 + 68*mano).


// IDA L239: v13 = *(unsigned char *)(dword_7D7809C + CharacterAttribute + 87).
// El indice es SelectedSkillSlot (el slot que Attack acaba de sembrar en L1425 con
// *(BYTE *)(Hero + EntityOffset(913))), no Hero+913 releido. Coinciden en el camino de Attack,
// pero UseSkillWarrior usa el mismo global y conviene mantenerlos atados.
static BYTE ItemEquip_SelectedSkill()            // IDA: v13
{
    BYTE* const attributes = (BYTE*)(uintptr_t)CharacterAttributePtr;   // IDA: CharacterAttribute
    if (!attributes)
        return 0;
    return attributes[(BYTE)SelectedSkillSlot + 87];
}

// IDA: Item_Equip @ 0x483B30, L284-505 and LABEL_149-216. Both the direct
// 43/47/49 path and the per-item Special[] path use the same C1:05:26 request
// when mana is insufficient. Item_Equip owns its own return/continue behavior.
static void ItemEquip_UseManaScroll97k(int inventorySlot /* IDA: sub_482BE0(3) */)
{
    if (inventorySlot == -1)
        return;
    if (WarehouseOpened || TradeOpened) {
        UIChatLogWindow_AddText("ERROR", GlobalText[474], 2); // IDA: GlobalText[474]
        return;
    }
    if (EnableUse > 0)
        return;

    EnableUse = 10;
    const BYTE packet[5] = { 0xC1, 5, 0x26, (BYTE)(inventorySlot + 12), 0 };
    gNetwork.Send(packet, sizeof(packet));

    // IDA: *(&OffsetInventoryItems.Type + 34 * inventorySlot). Type is a
    // WORD, hence the 34-WORD = 68-byte ITEM stride.
    const WORD itemType = (WORD)ItemBehaviorType(((ITEM*)OffsetInventoryItems)[inventorySlot].Type);   // 0.97.20
    if (itemType == 448)
        PlayBuffer(33, 0, 0);
    else if (itemType >= 449 && itemType <= 457)
        PlayBuffer(32, 0, 0);
}

// IDA: sub_483780 @ 0x00483780 (936 bytes)
//   char __cdecl sub_483780(int sy, DWORD a2, int a3, int a4)
//   sy = CHARACTER*, a2 = OBJECT*, a3 = ITEM* (no se usa en el cuerpo), a4 = skill.
// Nombres: skill = a4, target = CharactersClient[SelectedCharacter],
// routeReach = SkillAttribute[40*a4+38]*1.2 (v12 antes del override), reach = v12.
static char ItemEquip_UseSelectedTargetSkill(intptr_t character /* IDA: sy */,
                                             intptr_t object    /* IDA: a2 */,
                                             BYTE  skill     /* IDA: a4 */)
{
    if (SelectedCharacter == -1 || !character || !object)
        return 0;                                     // IDA L38-41

    BYTE* const caster = (BYTE*)(uintptr_t)character;
    BYTE* const target = (BYTE*)(uintptr_t)CharactersClient + CHARACTER_STRIDE * (int)SelectedCharacter;
    // IDA L44-49: sub_483780 es duenio del cast encolado; a diferencia del camino
    // de rango generico de Attack limpia el flag pendiente antes de anotar el slot.
    SkillModeFlag = 0;                                 // IDA: dword_7D78098 = 0
    SelectedSkillSlot = skill;                             // IDA: dword_7D7809C = a4
    MovementSkillTarget = (DWORD)SelectedCharacter;          // IDA: MovementSkillTarget

    const int targetX = (int)(*(float*)(target + 16) * 0.01f);   // IDA: TargetX
    const int targetY = (int)(*(float*)(target + 20) * 0.01f);   // IDA: TargetY (v5)
    TargetX = (DWORD)targetX;
    TargetY = (DWORD)targetY;
    const float dx = *(float*)(object + 16) - (targetX * 100.0f + 50.0f);  // IDA: v14
    const float dy = *(float*)(object + 20) - (targetY * 100.0f + 50.0f);  // IDA: v13
    BYTE* const skillInfo = (BYTE*)SkillAttribute.Raw + skill * 0x28;
    const float routeReach = skillInfo[0x26] * 1.2f;  // IDA L98-99: v33 * 1.2
    float reach = routeReach;                         // IDA: v12
    if (gMapManager.GetCurrentMap() >= 11 && gMapManager.GetCurrentMap() <= 16 && skill >= 19 && skill <= 23)
        reach = 1.8f;                                 // IDA L100-103

    if (dx * dx + dy * dy > reach * reach * 10000.0f) {   // IDA L106: v12*100 < sqrt(...)
        // IDA L145-146: el pathfind usa routeReach, NO el override de 1.8.
        if (!Path_FindRoute(AsCharacter(character)->PositionX, AsCharacter(character)->PositionY,
                            targetX, targetY, caster + EntityOffset(852), routeReach))
            return 0;                                 // IDA: goto LABEL_33 con v30 = 0
        caster[EntityOffset(748)] = 1;                              // IDA L150
        caster[EntityOffset(749)] = 5;                              // IDA L151
        // IDA: sub_483780 (0x00483780).
        // DESVIACION (fix del DLL, Patchs.cpp 0x00483AC5): avisar al server del camino al perseguir para atacar.
        Combat_SendMovePathPacket(AsCharacter(character), AsObject(character));
        return 1;
    }

    Combat_UseWarriorSkill((intptr_t)character, (intptr_t)object);  // IDA L155: UseSkillWarrior
    return 1;                                         // IDA L157: v30 = 1
}

// IDA L551-1172 (LABEL_25): recorre la lista de opciones especiales del ITEM
// equipado y solo despacha el skill si el arma efectivamente lo concede.
//   *(BYTE *)(a2 + 36)      = ITEM::SpecialNum
//   *(BYTE *)(a2 + 37 + i)  = ITEM::Special[i]
// ItemConvert (0x0047B910 L342-430) es quien mete ahi los ids 18..24, 49 y 56
// cuando el item trae la opcion Skill (Attribute1 & 0x80).
static char ItemEquip_DispatchFromItemSkillList(intptr_t character, intptr_t object, BYTE* item)
{
    BYTE* const attributes = (BYTE*)(uintptr_t)CharacterAttributePtr;
    if (!attributes || !Hero || !item)
        return 0;

    const BYTE selected = attributes[(BYTE)*(BYTE*)(Hero + EntityOffset(913)) + 87];   // IDA L558
    const int  count    = (int)item[36];                                 // IDA: SpecialNum
    char result = 0;                                                     // IDA: v136

    for (int i = 0; i < count; ++i) {                 // IDA L556 / L1167-1172
        const BYTE skill = item[37 + i];              // IDA: v51[v50 + 37]
        if (skill != selected)
            continue;                                 // IDA L558

        // IDA L560-561: el 4o argumento se reusa como coste de mana y se compara
        // contra CharacterAttribute+30.
        int manaCost = 0;
        GetSkillInformation((int)skill, 1, 0, &manaCost, 0, 0);
        if ((int)*(unsigned short*)(attributes + 30) < manaCost) {
            ItemEquip_UseManaScroll97k(Item_FindQuickSlotByCategory(3)); // IDA L909-1161
            continue;
        }

        switch (skill) {
        case 0x12: {                                  // IDA L565: skill 18
            // El objetivo es la key del propio heroe, no SelectedCharacter.
            *(BYTE*)(uintptr_t)(character + EntityOffset(748)) = 0;
            if (*(WORD*)(uintptr_t)(character + 2) == 390)
                SetAction(AsObject(character), 92);     // IDA: SetAction(v4, 92)
            else
                SetPlayerAttack(AsCharacter(character), 0, 0, 0); // IDA: SetPlayerAttack(v4)

            const DWORD now = Platform::GetTimer().Ticks();          // IDA L599-603
            if ((DWORD)(now - g_dwLatestMagicTick) <= 300) { result = 1; break; }
            g_dwLatestMagicTick = now;
            const WORD heroKey = *(WORD*)(Hero + EntityOffset(476)); // IDA: *(_WORD *)(Hero + EntityOffset(476))
            BYTE packet[6] = { 0xC1, 6, 0x19, 18,
                               (BYTE)(heroKey >> 8), (BYTE)heroKey };
            gNetwork.Send(packet, sizeof(packet));
            result = 1;                                // IDA L893: v136 = 1
            break;
        }
        case 0x13: case 0x14: case 0x15:              // IDA L895-904: 19..23 y 49
        case 0x16: case 0x17: case 0x31:
            if (CheckAttack())                        // IDA: CheckAttack()
                result = ItemEquip_UseSelectedTargetSkill(character, object, skill);
            break;
        default:                                       // IDA L906: goto LABEL_217
            break;
        }
    }
    return result;
}

char __cdecl Item_Equip(intptr_t character /* IDA: o */, intptr_t object /* IDA: a2 */)
{
    if (!character || !object)
        return 0;

    // OJO con la firma historica: el binario llama Item_Equip(c, item) y despues
    // usa o (= nuestro `character`) tanto de CHARACTER* como de OBJECT*, y a2
    // (= nuestro `object`) como el ITEM equipado. Los nombres de los parametros
    // quedaron invertidos en el port; se conservan por compatibilidad de callers.
    BYTE* const caster = (BYTE*)(uintptr_t)character;
    BYTE* const item   = (BYTE*)(uintptr_t)object;

    const WORD type   = *(WORD*)(caster + 2);          // IDA: *(_WORD *)(o + 2)
    const BYTE action = caster[EntityOffset(261)];                   // IDA: v5

    // IDA L201-212: rechaza las animaciones de arranque de ataque.
    if (type == 390) {
        if (action == 92 || (action >= 56 && action <= 59) || action == 81)
            return 0;
    } else if (action >= 3 && action <= 4) {
        return 0;
    }

    const BYTE skill = ItemEquip_SelectedSkill();      // IDA: v13
    bool useDirectPath = true;                         // false == goto LABEL_25

    // IDA L251-283.
    if (skill == 47) {
        const WORD mount = *(WORD*)(Hero + EntityOffset(696));       // IDA: v17
        if (mount != MODEL_HELPER_UNIRIA && mount != MODEL_HELPER_DINORANT) {
            // IDA L256: sin montura NO devuelve 0 — cae en LABEL_25 y el skill
            // puede salir igual por la lista de opciones del arma. El port
            // anterior cortaba aca con `return 0`.
            useDirectPath = false;
        } else {
            if (type != 390)
                return 0;
            const WORD weapon = *(WORD*)(Hero + EntityOffset(624));  // IDA: v26
            if (weapon == 0xFFFF || weapon < 496 || weapon >= 528)
                return 0;
        }
    } else if (skill != 49) {
        if (skill != 43) {
            useDirectPath = false;                     // IDA L272: goto LABEL_25
        } else {
            if (type != 390)
                return 0;
            const WORD weapon = *(WORD*)(Hero + EntityOffset(624));  // IDA: v21
            if (weapon == 0xFFFF || (weapon >= 560 && weapon < 592))
                return 0;
        }
    }

    if (useDirectPath) {
        // IDA L284-522.
        BYTE* const attributes = (BYTE*)(uintptr_t)CharacterAttributePtr;
        int piMana = 0, piSkillMana = 0;
        GetSkillInformation((int)skill, 1, 0, &piMana, 0, &piSkillMana);
        if (!attributes)
            return 0;
        if ((int)*(unsigned short*)(attributes + 30) < piMana) {
            ItemEquip_UseManaScroll97k(Item_FindQuickSlotByCategory(3)); // IDA L285-505
            return 0;
        }
        if (piSkillMana > (int)*(unsigned short*)(attributes + 36))
            return 0;                                  // IDA L516-518
        if (CheckAttack())                            // IDA L520: CheckAttack()
            return ItemEquip_UseSelectedTargetSkill(character, character, skill);
        // IDA: si CheckAttack falla NO retorna — sigue por LABEL_25.
    }

    return ItemEquip_DispatchFromItemSkillList(character, character, item);
}

// Item_EquipmentAutoSwap.cpp


extern "C" void __cdecl UI_Main(int slot_idx, short* inv_base, unsigned int gridW);

// IDA: sub_48B680 @ 0x0048B680 (1006 bytes) — sin nombre en el binario;
// `Item_AutoEquipAmmo` es el alias del port.  Auto-swap de arma de Elf.
// 1. Calls FUN_004824c0() to get equipped weapon type index.
// 2. If weapon == -1, returns immediately (no weapon equipped).
// 3. anti-tamper hash table — skipped (encrypt CharacterMachine)
// 4. If class == elf (2) and ItemPickedFlag == 0:
//    reads weapon item types from CharacterMachine equipment slots.
//    - If elf-bow (type 0x80..0x86 or 0x91) equipped and crossbow slot empty:
//      copies item to pPickedItem, sends equipment swap request to slot 0.
//    - If crossbow (type 0x88..0x8E or 0x90..0x9F) equipped and bow slot empty:
//      copies item to pPickedItem, sends equipment swap request to slot 1.
// 5. anti-tamper hash table — skipped (decrypt CharacterMachine)
//
// The input parameter is an artefact of the caller's stack in the original
// declaration.  0048B685 always obtains the actual source slot itself through
// FUN_004824C0, then uses that slot for the local drag state and the 0x24 item
// move request.  The encrypted CharacterMachine bookkeeping surrounding this
// logic is intentionally not reproduced here.
// IDA: sub_48B680 (0x0048B680)
void __cdecl Item_AutoEquipAmmo(int /*unused*/) {
    const int inventorySlot = Item_FindElfWeaponInventorySlot();
    if (inventorySlot < 0 || inventorySlot >= 64)
        return;

    BYTE* const characterMachine = (BYTE*)(uintptr_t)CharacterMachinePtr;
    BYTE* const characterAttribute = (BYTE*)(uintptr_t)CharacterAttributePtr;
    if (!characterMachine || !characterAttribute)
        return;

    // 0048B762..0048B78A: only an unblocked Elf enables the two-hand swap.
    if ((characterAttribute[11] & 7) != 2 || ItemPickedFlag != 0)
        return;

    // IDA sub_48B680 L120-146.  Los slots estaban invertidos:
    //
    //   if ( (v18 >= 128 && v18 < 135 || v18 == 145) && *v25 == -1 )
    //   { ... TargetInvSlot = 0; SendRequestEquipmentItem(0, v19, 0, 0); }   // slot 0
    //   else
    //   {
    //       v20 = *v25;
    //       if ( v20 >= 136 && v20 < 143 || v20 >= 144 && v20 < 160 && v18 == -1 )
    //       { ... TargetInvSlot = 1; SendRequestEquipmentItem(0, v21, 0, 1); } // slot 1
    //   }
    //
    // `v18` es el test de ARCO y `v20` el de BALLESTA.  Segun sub_4824C0 L76-88
    const short bowSlotType      = (short)ItemBehaviorType(*(const short*)(characterMachine + 604));  // IDA: v18
    const short crossbowSlotType = (short)ItemBehaviorType(*(const short*)(characterMachine + 536));  // IDA: v20 / *v25

    int targetEquipmentSlot = -1;
    const char* chatId = nullptr;
    if (((bowSlotType >= 128 && bowSlotType < 135) || bowSlotType == 145)
        && crossbowSlotType == -1)
    {
        targetEquipmentSlot = 0;                       // arco -> flechas al slot 0
        chatId = (const char*)&AutoSwapChatIdA;
    }
    else if ((crossbowSlotType >= 136 && crossbowSlotType < 143)
          || (crossbowSlotType >= 144 && crossbowSlotType < 160 && bowSlotType == -1))
    {
        targetEquipmentSlot = 1;                       // ballesta -> bolts al slot 1
        chatId = (const char*)&AutoSwapChatIdB;
    }
    else
    {
        return;
    }

    ITEM* const source = (ITEM*)(OffsetInventoryItems + (size_t)inventorySlot * sizeof(ITEM));
    memcpy(PickedItemData, source, sizeof(ITEM));

    const int encodedSourceSlot = inventorySlot + 12;
    UI_Main(encodedSourceSlot, (short*)OffsetInventoryItems, 8);
    TargetInvSlot = (DWORD)targetEquipmentSlot;
    SendRequestEquipmentItem(0, encodedSourceSlot, (ITEM*)PickedItemData,
                                  0, targetEquipmentSlot);
    UIChatLogWindow_AddText(chatId, GlobalText[250], 1);
}

// Item_EquipmentQueries.cpp


// FUN_004824c0 @ 0x004824C0 (~266 lines) — get equipped weapon type (primary)
// Decrypts CharacterMachine, checks class!=elf, returns weapon type index or -1.
// IDA: FUN_004824c0
int __stdcall Item_FindElfWeaponInventorySlot(void) {
    // 0x004824C0 — Get equipped weapon type (primary hand)
    // anti-tamper hash table — skipped (encrypt/decrypt CharacterMachine)

    // IDA sub_4824C0 L41-88:
    //   CharacterAttribute + 11
    //   v6  = *(short *)(CharacterMachine + 536)
    //   v28 = *(short *)(CharacterMachine + 604)
    // (offsets en BYTES; 268/302 serían los índices de short).
    //
    // Reparto de slots (confirmado por sub_4824C0 y por CreateArrow 0x474370):
    //   CharacterMachine + 536 (slot 0) -> BALLESTA (136-142, 144, 146)
    //   CharacterMachine + 604 (slot 1) -> ARCO     (128-134, 145)
    // y la municion va al slot que queda libre: Arrows (143) con arco, Bolts
    // (135) con ballesta.
    const char* const cmBytes = (const char*)(uintptr_t)CharacterMachinePtr;
    const char* const caBytes = (const char*)(uintptr_t)CharacterAttributePtr;
    if (!cmBytes || !caBytes)
        return -1;

    if ((caBytes[11] & 7) != 2)                       // IDA: CharacterAttribute + 11
        return -1;

    // 0.97.20: un arco o ballesta agregado se trata como el vanilla que imita.
    const short slot0 = (short)ItemBehaviorType(*(const short*)(cmBytes + 536));   // IDA: v6
    const short slot1 = (short)ItemBehaviorType(*(const short*)(cmBytes + 604));   // IDA: v28

    int weaponGroup;                                       // IDA: v12
    if ((slot1 >= 128 && slot1 < 135) || slot1 == 145)
        weaponGroup = 143;                                 // arco  -> Arrows
    else if ((slot0 < 136 || slot0 >= 143) && (slot0 < 144 || slot0 >= 160))
        weaponGroup = slot1;                               // ni arco ni ballesta
    else
        weaponGroup = 135;                                 // ballesta -> Bolts


    // Scan equipment table from InventoryGridEnd downward (stride 0x11 dwords = 0x44 bytes per slot)
    // 8 rows x 8 columns, looking for first slot matching weaponGroup with durability > 0
    //
    // El original corta con `if ((int)piRow < 0x7ea9328) return -1;` (dirección
    // absoluta del binario); acá es un contador explícito de 8 columnas
    // ((0x7EA9504 - 0x7EA9328) / 68 + 1 = 8), con `col` de 7 a 0.
    int* piRow = &InventoryGridEnd;
    int col = 7;
    for (int outer = 0; outer < 8; ++outer) {
        int slotIdx = col + 0x38;
        int* piSlot = piRow;
        for (int row = 7; row >= 0; --row) {
            if ((short)*(piSlot - 0x0E) == (short)weaponGroup && *piSlot > 0) {
                return slotIdx;
            }
            piSlot -= 0x88;
            slotIdx -= 8;
        }
        piRow -= 0x11;
        col--;
    }
    return -1;
}

// FUN_00482850 @ 0x00482850 - sub_482850: cuenta la municion del inventario
// IDA: FUN_00482850
// La copia VIVA de sub_482850 es `FUN_00482850_` (src/HUD_Pass3.cpp),
// que es la que llama RenderNumArrow -- el unico caller que tiene la funcion en
// el binario (dos veces, 0x4BF77D y 0x4BF821).  Esta entrada existia como una
// segunda implementacion del mismo simbolo y estaba mal en tres accesos
// (`ca + 0` por `ca + 11`, y los dos slots de mano leidos como indices de short
// en vez de offsets de byte), ademas de cruzar las dos manos en el arbol de
// decision y devolver -1 donde el binario devuelve 0.  Como no tenia callers,
// nadie lo notaba: era exactamente el patron de simbolo duplicado que ya mordio
// con OpenSMDFile, RenderText y SetPlayerStop.  Ahora delega, asi las dos no
// pueden volver a divergir.
extern "C" int __cdecl FUN_00482850_(void);
int __stdcall Item_CountElfWeaponInventorySlots(void) {
    return FUN_00482850_();
}

// FUN_00482e40 @ 0x00482E40 (~109 lines) — count equipped items of weapon group
// param_1: 0=right, 1=left, 2=crossbow. Reads QKeyItemType/c64/c68.
// Scans 8x4 inventory grid counting matching weapon types.
// IDA: FUN_00482e40
int __cdecl Item_CountWeaponGroupItems(int a1)
{
  char v1; // bl
  int v2; // ecx
  int v3; // ebp
  int v4; // edi
  int *v5; // esi
  int *v6; // ecx
  int v7; // edx
  int v9; // [esp+10h] [ebp+4h]

  v1 = 0;
  if ( a1 )
  {
    if ( a1 == 1 )
    {
      v2 = WKeyItemType;
      switch ( WKeyItemType )
      {
        case 456:
          goto LABEL_17;
        case 457:
        case 458:   // IDA 0x482E40 L26-27 lo tiene y faltaba
        case 468:
          goto LABEL_16;
        default:
          if ( WKeyItemType >= 448 && WKeyItemType <= 451 )
          {
            goto LABEL_20;
          }
          goto LABEL_13;
      }
    }
    if ( a1 == 2 )
    {
      v2 = EKeyItemType;
      // IDA: `dword_559C68 >= 457 && (dword_559C68 <= 458 || dword_559C68 == 468)`
      // o sea {457, 458, 468}; el port se habia comido el 458.
      if ( EKeyItemType >= 457 && (EKeyItemType <= 458 || EKeyItemType == 468) )
      {
        v3 = EKeyItemType;
        v1 = 1;
      }
      else if ( EKeyItemType < 448 || EKeyItemType > 451 )
      {
        if ( EKeyItemType < 452 || EKeyItemType > 454 )
        {
          v2 = 456;
          v3 = 456;
        }
        else
        {
LABEL_13:
          v2 = 454;
          v3 = 452;
        }
      }
      else
      {
        v2 = 451;
        v3 = 448;
      }
    }
    else
    {
      v2 = a1;
      v3 = a1;
    }
  }
  else
  {
    v2 = QKeyItemType;
    switch ( QKeyItemType )
    {
      case 0x1C8:
        goto LABEL_17;
      case 0x1C9:
      case 0x1D4:
LABEL_16:
        v1 = 1;
LABEL_17:
        v3 = v2;
        break;
      default:
        if ( QKeyItemType < 452 || QKeyItemType > 454 )
        {
LABEL_20:
          v2 = 451;
          v3 = 448;
        }
        else
        {
          v2 = 454;
          v3 = 452;
        }
        break;
    }
  }
  v4 = 0;
  v9 = v2;
  if ( v2 < v3 )
  {
    return 0;
  }
  do
  {
    v5 = (int *)&InventoryGridEnd;
    int columns = 8;
    do
    {
      v6 = v5;
      v7 = 8;
      do
      {
        if ( *((short *)v6 - 28) == v9 && *v6 > 0 )
        {
          if ( v1 )
          {
            ++v4;
          }
          else
          {
            v4 += *((unsigned char *)v6 - 30);
          }
        }
        v6 -= 136;
        --v7;
      }
      while ( v7 );
      v5 -= 17;
    }
    while ( --columns );
    --v9;
  }
  while ( v9 >= v3 );
  return v4;
}

// Item_EquipSlots.cpp
// Casilleros de equipo del inventario: qué item puede ir en cada uno.
extern "C" const char* Guild_GetMarkName(int row);
void Terrain_BeginBufferedPass();

// El rango de guild pide C1 plano (Encrypt=0).
extern "C" void GuildCreator_CloseFromResult(void);

// Inventory pool bases — defined in src/HUD_Pass3.cpp.
// Lo usan los llamadores de Inventory_ClickHandler de abajo para recorrer los arrays de grilla correctos.
extern "C" BYTE OffsetInventoryItems[];
extern "C" BOOL ChaosBoxRequestClose(void);
extern "C" BYTE Inventory[];
extern "C" BYTE ShopItems[];   // pool dedicado de la tienda
extern "C" BYTE OffsetTradeItems[];
extern "C" BYTE OffsetWarehouseItems[];
extern "C" BYTE OffsetMixItems[];

// Regla de sub_4CDC70 para soltar `item` en el casillero `a5`: clase, dos
// manos, flechas, stats, nivel y restricciones de mapa.  La comparte el
// click derecho para equipar (RightClickMove.cpp).
bool Equip_CanPlace(const ITEM* item, int a5)
{
    if (!item || !CharacterMachine || !CharacterAttribute || !Hero || !ItemAttributeBase) return false;
    BYTE* const CM = (BYTE*)CharacterMachine;
    BYTE* const CA = (BYTE*)CharacterAttribute;
    ITEM_ATTRIBUTE* const IA = (ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase;
    // 0.97.20: las reglas por rango de tipo usan el vanilla que imita un
    // agregado; la clase requerida es la del propio item.
    const short pt    = (short)ItemBehaviorType(item->Type);
    // 0.97.20: los agregados se validan como el vanilla que imitan.
    const short left  = (short)ItemBehaviorType(*(short*)(CM + 536));
    const short right = (short)ItemBehaviorType(*(short*)(CM + 604));
    const int   cls   = CA[11] & 7;
    const BYTE* req   = IA[item->Type].RequireClass;
    bool ok = true;

    if ((*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->Class & 7) == 3) {       // Magic Gladiator
        if (!req[3] && !req[0] && !req[1]) ok = false;
    } else if (!req[*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->Class & 7]) {
        ok = false;
    }

    bool rightHandChecks = false;
    if (pt != 135 && pt != 143) {
        if (left != -1 && left != 135 && left != 143 && a5 == 1) {
            if (IA[pt].Width >= 2 && (pt < 192 || pt >= 224)) ok = false;
            if (IA[left].Width >= 2) ok = false;
        }
        if (right != -1 && right != 135 && right != 143 && a5 == 0) {
            if (IA[pt].Width >= 2) ok = false;
            if (IA[right].Width >= 2 && (right < 192 || right >= 224)) ok = false;
            rightHandChecks = true;                         // LABEL_118
        }
    }
    if (!rightHandChecks && a5 == 1) {
        if (pt == 143) ok = false;
        if (cls == 0 || cls == 2) {
            if (pt >= 0 && pt < 128) ok = false;
            if (pt >= 160 && pt < 192) ok = false;
            if (left == 143) {
                if (pt == 135 || pt < 128 || pt > 160) ok = false;
            } else if (pt == 135 && left != -1 && (left < 128 || left > 160)) {
                ok = false;
            }
        }
    } else if (rightHandChecks || a5 == 0) {
        // LABEL_118
        if (pt == 135) ok = false;
        if (cls == 2 && right == 135 && (pt < 128 || pt >= 160 || pt == 143)) ok = false;
    }

    // LABEL_164
    if (pt >= 430 && pt <= 435) ok = false;
    if (item->RequireStrength  > *(WORD*)(CA + 20)) ok = false;
    if (item->RequireDexterity > *(WORD*)(CA + 22)) ok = false;
    if (item->RequireEnergy    > *(WORD*)(CA + 26)) ok = false;
    const BYTE part = item->Part;
    if ((part >= 7 && part <= 11) && item->RequireLevel > *(WORD*)(CA + 14)) ok = false;

    bool invalid = false;
    if (part == 7) {
        if (pt >= 392 && pt < 416) invalid = true;
    } else if (part == 8) {
        if ((int)gMapManager.GetCurrentMap() == 7) {
            if (pt == 418 || pt == 419) invalid = true;
        } else if ((int)gMapManager.GetCurrentMap() == 10 && pt == 418) {
            invalid = true;
        }
    }
    if (!invalid && !ok) invalid = true;                    // LABEL_231
    if (!invalid && part != (BYTE)a5) {
        if (part == 10) {
            if (a5 != 11) invalid = true;
        } else if (part != 0 || a5 != 1 || IA[pt].Width >= 2) {
            invalid = true;
        }
    }
    return !invalid;
}

// Item_RenderEquipSlots @ 0x004D1FC0 — Render Character Equipment Slots (12 slots).
// Port FIEL del IDA: 12 llamadas a sub_4CDC70(x, y, w, h, slotIdx) renderizando
// los slots del Character panel. STRUCT_DECRYPT/ENCRYPT (HashTable obfuscation)
// skipped per project policy.
//
// Slot layout (per IDA decompile):
//   slot  0 @ ( 15,  89) 40x60  Weapon LEFT     (CharacterMachine + 536)
//   slot  1 @ (134,  89) 40x60  Weapon RIGHT    (+ 604)
//   slot  2 @ ( 75,  46) 40x40  Helmet          (+ 672)  — se saltea si clase == 3 (MG)
//   slot  3 @ ( 75,  89) 40x60  Armor           (+ 740)
//   slot  4 @ ( 75, 152) 40x40  Pants           (+ 808)
//   slot  5 @ ( 15, 152) 40x40  Gloves          (+ 876)
//   slot  6 @ (134, 152) 40x40  Boots           (+ 944)
//   slot  7 @ (115,  46) 60x40  Wings           (+1012)
//   slot  8 @ ( 15,  46) 40x40  Helper / Pet    (+1080)
//   slot  9 @ ( 55,  89) 20x20  Ring 1          (+1148)
//   slot 10 @ ( 55, 152) 20x20  Ring 2          (+1216)
//   slot 11 @ (115, 152) 20x20  Pendant         (+1284)
//
// IDA: sub_4CDC70 (0x004CDC70) — casillero de equipo del inventario.
// NO dibuja: es la logica del casillero (el item lo dibuja RenderEquipment3D).
//   * Sin item levantado: hover (tooltip + Color 2), martillo de reparar (0x34)
//     y levantar el item equipado (SetCharacterClass, DeleteBug del pet).
//   * Con item levantado: valida si se puede equipar en este casillero (clase,
//     dos manos, flechas, stats, nivel, restricciones de mapa), pinta la casilla
//     (Color 2 = valido, 3 = invalido) y con click manda el 0x24.
extern "C" void __cdecl SyncPickedItemVisualState(void);
extern "C" void __cdecl Item_EquipSlotLogic(float sx, float sy, float w, float h, int slotIdx)
{
    if ((int)EnableUse > 0 || ItemMoveInFlightFlag /* EquipmentItem */) return;
    if (!CharacterMachine || !CharacterAttribute || !Hero || !ItemAttributeBase) return;

    const int  a5  = slotIdx;
    const int  x0  = (int)InventoryStartX + (int)sx;          // InventoryStartX + a1
    const int  y0  = (int)InventoryStartY + (int)sy;          // InventoryStartY + a2
    const int  mx  = (int)MouseX;
    const int  my  = (int)MouseY;
    const bool inside = mx >= x0 && (double)x0 + w > (double)mx &&
                        my >= y0 && (double)y0 + h > (double)my;
    BYTE* const CM   = (BYTE*)CharacterMachine;
    BYTE* const CA   = (BYTE*)CharacterAttribute;
    BYTE* const slot = CM + 536 + 68 * a5;
    ITEM_ATTRIBUTE* const IA = (ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase;
    ITEM* const picked = (ITEM*)PickedItemData;              // pPickedItem

    // ── Sin item levantado ────────────────────────────────────────────────
    if ((int)ItemPickedFlag <= 0) {
        const short type = *(short*)slot;
        if (type == -1 || !inside) return;
        InventorySpecialModeFlag = 1;                                   // 0x07EAA164
        // DESVIACION (DLL RightClickMove.cpp CheckUnequipItem): click derecho
        // manda el item al primer hueco libre del inventario.
        const bool rightClick = !MouseLButtonPush && MouseRButtonPush != 0;
        int unequipTarget = -1;
        if (rightClick) {
            MouseRButtonPush = 0;
            if (RepairEnableFlag) return;                       // modo reparar
            unequipTarget = RightClickMove_FindInventorySlot(type);
            if (unequipTarget < 0) return;
        }
        if (!MouseLButtonPush && !rightClick) {                 // MouseLButtonPush
            slot[64] = 2;                                   // Color: hover
            ItemRenderMode = 0;                               // 0x07EA9844
            CheckInventoryPtr = (uintptr_t)slot;          // CheckInventory
            TooltipPosY = (DWORD)y0;                       // sy
            TooltipPosX = (DWORD)(x0 + (int)w / 2);        // sx
            return;
        }
        if (Teleport) return;                           // Teleport
        if (RepairEnableFlag) {                                 // RepairEnable_0
            const int kind = ItemBehaviorType(type);        // 0.97.20
            if ((kind >= 416 && kind <= 419) || kind == 426 || kind == 135 ||
                kind == 143 || kind >= 448 || (kind >= 391 && kind <= 403) ||
                (kind >= 430 && kind <= 435))
                return;
            MouseLButtonPush = 0;
            BYTE pkt[5] = { 0xC1, 0x05, 0x34, (BYTE)a5, (BYTE)RepairEnable };
            gNetwork.Send(pkt, sizeof(pkt));
            return;
        }
        MouseLButtonPush = 0;
        if ((int)gMapManager.GetCurrentMap() == 10) {
            // Icarus: no se puede sacar el unico item que permite volar
            // (alas 384..390 o Dinorant 419).
            int flying = 0;
            // 0.97.20: alas y Dinorant se reconocen por el comportamiento.
            const short wing = (short)ItemBehaviorType(*(short*)(CM + 1012));
            if (wing >= 384 && wing <= 390) flying = 1;
            if (ItemBehaviorType(*(short*)(CM + 1080)) >= 419) ++flying;
            const int kind = ItemBehaviorType(type);
            if (flying <= 1 && ((kind >= 384 && kind <= 390) || kind == 419))
                return;
        }
        InventoryBasePtr = &OffsetInventoryItems[0];
        memcpy(PickedItemData, slot, 0x44);                   // pPickedItem = *slot
        ItemPickedFlag = 1;                                   // pPickedItem.Key (copia del port)
        SyncPickedItemVisualState();
        g_ItemMoveSourcePool = &OffsetInventoryItems[0];
        g_ItemMoveTargetPool = 0;
        *(short*)slot = -1;
        *(int*)(slot + 4) = 0;
        slot[27] = 0;
        SourceInvSlot = (DWORD)a5;                           // Inventory[32].Type
        SetCharacterClass(AsCharacter(Hero));         // SetCharacterClass(Hero)
        CheckInventoryPtr = 0;                                   // CheckInventory
        PlayBuffer(29, 0, 0);
        if (a5 == 8)
            DeleteBug((intptr_t)Hero);
        if (rightClick) {
            TargetInvSlot = (DWORD)(unequipTarget + 12);
            ItemMoveInFlightFlag = 1;                               // EquipmentItem
            g_ItemMoveTargetPool = &OffsetInventoryItems[0];
            SendRequestEquipmentItem(0, a5, picked, 0, unequipTarget + 12);
        }
        return;
    }

    // ── Con item levantado ────────────────────────────────────────────────
    if (!inside) return;
    const short pt    = picked->Type;
    const short left  = *(short*)(CM + 536);
    const bool  invalid = !Equip_CanPlace(picked, a5);
    if (invalid) {                                          // LABEL_220
        slot[64] = 3;
        if (MouseLButtonPush) {
            MouseLButtonPush = 0;
            if (!ItemMoveInFlightFlag) Item_ReturnPickedItem();     // sub_4CD3B0
        }
        return;
    }

    slot[64] = 2;
    if (!MouseLButtonPush) return;
    InventorySpecialModeFlag = 1;
    MouseLButtonPush = 0;
    TargetInvSlot = (DWORD)a5;
    if (a5 == 1 && pt >= 0 && pt < 96 && left == -1)
        TargetInvSlot = 0;

    const BYTE* src = InventoryBasePtr;
    BYTE srcFlag;
    if (src == &OffsetInventoryItems[0])      srcFlag = 0;
    else if (src == &OffsetWarehouseItems[0]) srcFlag = 2;
    else if (src == &OffsetMixItems[0])       srcFlag = 3;
    else                                      srcFlag = 1;  // trade

    if (srcFlag == 2 && StoragePinOkFlag && !ShopItemSelectionC) {
        // Baul con candado: pedir el PIN antes de sacar el item.
        EquipTargetSlot = (DWORD)a5;
        ShopContextB = SourceInvSlot;
        ShopContextA = 2;
        ShopContextC = 0;
        short* digits = (short*)&PinShuffleDigits;
        for (short i = 0; i < 10; ++i) digits[i] = i;
        for (int n = 0; n < 20; ++n) {
            const int a = rand() % 10, b = rand() % 10;
            if (a != b) {
                digits[a] ^= digits[b];
                digits[b] ^= digits[a];
                digits[a] ^= digits[b];
            }
        }
        PinInputModeState = 1;
        memset(PinBytesPart0Bits, 0, sizeof(PinBytesPart0Bits));
        return;
    }

    if (ItemMoveInFlightFlag) return;                               // EquipmentItem
    ItemMoveInFlightFlag = 1;
    g_ItemMoveSourcePool = InventoryBasePtr ? InventoryBasePtr
                                        : &OffsetInventoryItems[0];
    g_ItemMoveTargetPool = &OffsetInventoryItems[0];
    SendRequestEquipmentItem(srcFlag, (int)SourceInvSlot, picked, 0, (int)TargetInvSlot);
}

void __cdecl Item_RenderEquipSlots(void) {
    if (!CharacterAttribute) return;
    Item_EquipSlotLogic(15.0f,  46.0f,  40.0f, 40.0f, 8);
    Item_EquipSlotLogic(115.0f, 46.0f,  60.0f, 40.0f, 7);

    BYTE classByte = *(BYTE*)((BYTE*)CharacterAttribute + 11);
    if ((classByte & 7) != 3) {  // not SM (Soul Master)
        Item_EquipSlotLogic(75.0f,  46.0f,  40.0f, 40.0f, 2);
    }
    Item_EquipSlotLogic(75.0f,  89.0f,  40.0f, 60.0f, 3);
    Item_EquipSlotLogic(75.0f,  152.0f, 40.0f, 40.0f, 4);
    Item_EquipSlotLogic(15.0f,  89.0f,  40.0f, 60.0f, 0);
    Item_EquipSlotLogic(134.0f, 89.0f,  40.0f, 60.0f, 1);
    Item_EquipSlotLogic(15.0f,  152.0f, 40.0f, 40.0f, 5);
    Item_EquipSlotLogic(134.0f, 152.0f, 40.0f, 40.0f, 6);
    Item_EquipSlotLogic(55.0f,  89.0f,  20.0f, 20.0f, 9);
    Item_EquipSlotLogic(55.0f,  152.0f, 20.0f, 20.0f, 10);
    Item_EquipSlotLogic(115.0f, 152.0f, 20.0f, 20.0f, 11);
}

// Inventory_ClickHandler @ 0x004D23B0 — Inventory grid render + click dispatcher.
// Vive en `Item/Item_ClickHandler.cpp`. Signatura real (per IDA):
//   void __cdecl Inventory_ClickHandler(char* origin_x, int origin_y, short* inv_base,
//                             int grid_w, int grid_h, char mode_flag);

// Item_Inventory.cpp — port directo desde MU 0.52 (sub_404830 / sub_425850 / sub_428C30)
//
// El código de 0.52 está libre de anti-tamper / hash-table noise. Estructuras
// y offsets son idénticos a 0.97 (ITEM stride 68 B, grid 8×8 = 64 slots).
//
// Diferencias con 0.52 portadas a 0.97:
//   - 0.52 tenía 12 equipment slots + 64 inventory slots. 0.97 mantiene los 64
//     slots de inventario en OffsetInventoryItems[], pero las slots de
//     equipment viven en CharacterMachine (cm[0x10e]=helm, cm[0xfd]=armor, …).
//   - 0.52 stride per packet item: 4 bytes [type, level, gridX, gridY].
//     0.97 expande con durabilidad / serial / option byte; el server-emu mu-emu
//     que usamos manda 12 bytes per item — formato compatible verifica byte 0
//     antes de leer cells extras.
//   - Item dims (W×H): 0.52 los lee de byte_7A5999E/F (stride 45). 0.97 los
//     guarda en ItemAttribute (struct stride 64). Aquí accedemos via
//     `ItemAttribute[type].Width / .Height`.


extern "C" int __cdecl ConvertItemType(BYTE* Item);

// ── External handles -─────────────────────────────────────────────────────────
//
// OffsetInventoryItems[64 * 68] está en HUD_Pass3.cpp como `BYTE` array sized
// para el grid 8×8.  Cada slot es un ITEM (struct, 68 B).
extern "C" BYTE OffsetInventoryItems[];
extern "C" void HeroEquipWatchdog(CHARACTER* c);
extern int QKeyItemType;
extern int WKeyItemType;
extern int EKeyItemType;
extern "C" void __cdecl InsertInventoryItem(BYTE* Inv, int Width, int Height,
                                            int Index, BYTE* Item, bool First);

// ItemAttribute base — `(ITEM_ATTRIBUTE*)ItemAttributeBase` per HUD_Pass2.cpp:60.
// La tabla la carga `Item_LoadFromBmd` desde Data\Local\Item.bmd al startup.
// Si no está cargada (ItemAttribute=0 o type fuera de rango), defaulteamos
// a 1×1 (worst case visualmente, pero al menos el item aparece).
extern "C" uintptr_t ItemAttributeBase;

static inline ITEM_ATTRIBUTE* Item_GetAttribute(int type)
{
    const uintptr_t p = ItemAttribute_Base();
    if (!p) return nullptr;  // tabla sin cargar → no crash
    if (type < 0 || type >= ITEM_MAX_EX) return nullptr;   // 0.97.20: índice de 13 bits
    return &((ITEM_ATTRIBUTE*)(uintptr_t)p)[type];
}

static int FindFirstInventoryTypeInRange(int typeMin, int typeMax)
{
    if (typeMin > typeMax) {
        int tmp = typeMin;
        typeMin = typeMax;
        typeMax = tmp;
    }
    ITEM* g = (ITEM*)OffsetInventoryItems;
    for (int i = 0; i < 64; ++i) {
        const int kind = ItemBehaviorType(g[i].Type);   // 0.97.20: el hotbar guarda el vanilla
        if (kind >= typeMin && kind <= typeMax) {
            return kind;
        }
    }
    return -1;
}

static int FindFirstInventoryTypeExact(const int* types, int count)
{
    ITEM* g = (ITEM*)OffsetInventoryItems;
    for (int idx = 0; idx < count; ++idx) {
        int wanted = types[idx];
        for (int i = 0; i < 64; ++i) {
            if (ItemBehaviorType(g[i].Type) == wanted) {
                return wanted;
            }
        }
    }
    return -1;
}

extern "C" void __cdecl SeedQuickPotionTypesFromInventory(void);
void __cdecl SeedQuickPotionTypesFromInventory()
{
    // 97k HUD order in IDA (item group 14):
    //   slot 0 -> life group (449..451)
    //   slot 1 -> mana group (452..454)
    //   slot 2 -> auxiliary group
    QKeyItemType = 449;
    WKeyItemType = 452;
    EKeyItemType = 456;

    int hpType = FindFirstInventoryTypeInRange(451, 449);
    if (hpType == -1) hpType = FindFirstInventoryTypeInRange(448, 448);
    if (hpType != -1) QKeyItemType = hpType;

    int mpType = FindFirstInventoryTypeInRange(454, 452);
    if (mpType != -1) WKeyItemType = mpType;

    // Keep the auxiliary slot on real consumables only.
    // Town Portal Scroll (458) is intentionally excluded from the HUD hotbar.
    static const int kAuxTypes[] = { 468, 457, 456 };
    int auxType = FindFirstInventoryTypeExact(kAuxTypes, 3);
    if (auxType != -1) EKeyItemType = auxType;
}



static inline int Item_GetWidth(int type)
{
    ITEM_ATTRIBUTE* a = Item_GetAttribute(type);
    return (a && a->Width  > 0 && a->Width  <= 8) ? (int)a->Width  : 1;
}

static inline int Item_GetHeight(int type)
{
    ITEM_ATTRIBUTE* a = Item_GetAttribute(type);
    return (a && a->Height > 0 && a->Height <= 8) ? (int)a->Height : 1;
}

// ── Item helper: ItemData_FillStats (0.52 sub_42DE30) ─────────────────────────
//
// En 0.52 esta función calcula damage/defense del item según su level y tabla
// base.  Aquí copiamos los stats directamente desde el ItemAttribute table.
static void ItemData_FillStats(ITEM* slot, int level)
{
    if (!slot) return;
    // Pre-compute durability si tenemos el ItemAttribute.
    ITEM_ATTRIBUTE* a = Item_GetAttribute(slot->Type);
    if (a) {
        slot->Defense       = a->Defense;
        slot->MagicDefense  = a->MagicDefense;
        slot->DamageMin     = a->DamageMin;
        slot->DamageMax     = a->DamageMax;
        slot->SuccessfulBlocking = a->DefenseRate;
        slot->WalkSpeed     = a->WalkSpeed;
        slot->WeaponSpeed   = a->AttackSpeed;
        // Los Require* quedan sembrados con el valor CRUDO de la tabla; el
        // requisito real lo calcula `ItemConvert` (0x0047B910) un par de lineas
        // mas abajo, escalandolo por el nivel del item:
        //     Require = 3 * attr.Require * (attr.Level + 3*itemLevel) / 100 + 20
        // Se dejan como fallback por si ItemConvert corta temprano (tabla sin
        // cargar), pero NO son el numero que debe mostrar el tooltip.
        slot->RequireLevel  = a->RequireLevel;
        slot->RequireStrength = a->RequireStrength;
        slot->RequireDexterity = a->RequireAgility;
        slot->RequireEnergy = a->RequireEnergy;
        slot->TwoHand       = a->TwoHand ? 1 : 0;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// AddItemToGrid (port directo de 0.52 sub_425850)
// ─────────────────────────────────────────────────────────────────────────────
//
//   gridBase  — `OffsetInventoryItems` (8×8 grid)  ó  Inventory (otro buffer)
//   gridW/H   — dims del grid (8/8 para inventario; otros valores para
//                trade/warehouse)
//   slotIdx   — celda objetivo:
//                 < 0          → invalid, skip
//                 [0..11]      → equipment slot (en 0.97 va a CharacterMachine,
//                                ver MapEquipmentSlot abajo)
//                 [12..N+11]   → cell index = slotIdx-12 → gridY*W + gridX
//   type      — item type (-1 = empty, no escribe nada)
//   level     — item level
//   optByte   — option byte (el 0.52 usa 1 valor; 0.97 mete 4 bytes en
//                Option1+SpecialNum+SpecialValue, aquí tomamos el primero)
//
// En 0.52 el equipment se guardaba en el mismo gridBase con índice <12. En
// nuestro 0.97 los slots de equipment NO viven en gridBase sino en
// CharacterMachine — los manejamos aparte vía MapEquipmentSlot.
// ─────────────────────────────────────────────────────────────────────────────

// CharacterMachine equipment layout in the client source is contiguous:
//   CharacterMachine + 536 + 68 * slot
// for slot 0..11.  This is the real 97k path used by the client source and
// matches the render-side helpers in ItemManager.cpp / PrintPlayer.cpp.
// Slot order:
//   0 WeaponR, 1 WeaponL, 2 Helm, 3 Armor, 4 Pants, 5 Gloves,
//   6 Boots, 7 Wing, 8 Helper, 9 Amulet, 10 RingR, 11 RingL.
static inline int GetEquipSlotByteOffset(int slotIdx)
{
    return 536 + (68 * slotIdx);
}

static void WriteEquipmentSlot(int slotIdx, int type, int level, BYTE optByte, BYTE durability, BYTE byteHi, BYTE extByte)
{
    // Cada slot es un struct ITEM (68 bytes) en CharacterMachine.
    // Layout real: CharacterMachine + 536 + 68*slot.
    // Los offsets de campo dentro de ITEM (en bytes desde slot start):
    //   +0  Type (short)
    //   +4  Level (int)
    //   +26 Durability (BYTE)
    //   +27 Option1 (BYTE)
    BYTE* cm = (BYTE*)(uintptr_t)CharacterMachinePtr;
    if (!cm) return;
    if (slotIdx < 0 || slotIdx >= 12) return;

    int byteOff = GetEquipSlotByteOffset(slotIdx);
    BYTE* slot = cm + byteOff;

    if (type < 0) {
        memset(slot, 0, sizeof(ITEM));
        AsItem(slot)->Type  = -1;
        AsItem(slot)->Key = 0;
        if (SceneFlag == 5 && Hero) {
            HeroEquipWatchdog(AsCharacter(Hero));
        }
        return;
    }

    memset(slot, 0, sizeof(ITEM));
    AsItem(slot)->Type  = (short)type;
    // Se guarda el byte de Option CRUDO (level<<3 codificado), como en
    // AddItemToGrid: el render hace `(Level >> 3) & 0xF` para sacar el +N
    // (sub_4E38B0 / Render_HotbarItems3D → RenderItem3D → RenderObjectScreen).
    AsItem(slot)->Level    = (int)optByte;
    AsItem(slot)->Durability  = durability;
    // Option1 = Attribute2 (byteHi = Item[3]): ahí viven los flags de EXCELLENT.
    // ItemConvert (0x47B910) hace `iItemExcel = Attribute2 & 63`, y esa es la
    // MISMA mascara 0x3F que testean CalcMaxDurability (0x4C45C0) y
    // RenderItemInfo sobre ip->Option1.
    AsItem(slot)->Option1  = byteHi;
    AsItem(slot)->Key = durability ? (DWORD)durability : 1u;
    AsItem(slot)->Unknown  = byteHi;
    AsItem(slot)->byColorState  = extByte;
    ItemData_FillStats((ITEM*)slot, level);
    ((ITEM*)slot)->Level = (int)optByte;
    ItemConvert(AsItem(slot), (int)optByte, (int)byteHi);
    // Slot ocupado real del equipo. En la base más nueva esto vive en Number;
    // en nuestra estructura 97k lo espejamos en Key.
    ITEM* equip = (ITEM*)slot;
    equip->Key = (AsItem(slot)->Key > 0) ? 1 : 0;
    equip->x = (BYTE)slotIdx;
    equip->y = 0;
    equip->Color = 0;
    if (SceneFlag == 5 && Hero) {
        HeroEquipWatchdog(AsCharacter(Hero));
    }
}

extern "C" void __cdecl AddItemToGrid(BYTE* gridBase, int gridW, int gridH,
                                       int slotIdx, int type, int level,
                                       BYTE optByte, BYTE fillFlag, BYTE durability, BYTE byteHi, BYTE extByte)
{
    if (type == 0xFF || type < 0) return;            // empty marker
    if (!gridBase) return;
    if (gridW <= 0 || gridH <= 0) return;

    bool isMainInventory = (gridBase == &OffsetInventoryItems[0]);

    // Equipment slot path
    if (isMainInventory && slotIdx >= 0 && slotIdx < 12) {
        WriteEquipmentSlot(slotIdx, type, level, optByte, durability, byteHi, extByte);
        return;
    }

    // Inventory cell path
    int cellIdx = isMainInventory ? (slotIdx - 12) : slotIdx;
    if (cellIdx < 0 || cellIdx >= gridW * gridH) return;

    int gridX = cellIdx % gridW;
    int gridY = cellIdx / gridW;

    int width  = Item_GetWidth(type);
    int height = Item_GetHeight(type);

    if (gridX + width  > gridW) width  = gridW - gridX;
    if (gridY + height > gridH) height = gridH - gridY;
    if (width <= 0 || height <= 0) return;

    for (int dy = 0; dy < height; ++dy) {
        for (int dx = 0; dx < width; ++dx) {
            int cx = gridX + dx;
            int cy = gridY + dy;
            ITEM* slot = (ITEM*)(gridBase + (cy * gridW + cx) * sizeof(ITEM));

            memset(slot, 0, sizeof(ITEM));
            slot->Type       = (short)type;
            slot->Level      = (int)optByte;
            // Durability = el byte de durabilidad del packet (no el byte de opciones).
            slot->Durability = durability;
            slot->Option1    = byteHi;   // Attribute2 — ver nota en WriteEquipmentSlot
            slot->Unknown    = byteHi;
            slot->byColorState = extByte;
            slot->x          = (BYTE)gridX;
            slot->y          = (BYTE)gridY;
            slot->Key        = (dx == 0 && dy == 0) ? 1u : 0u;  // primary cell flag
            slot->Color      = 0;

            ItemData_FillStats(slot, level);
            slot->Level      = (int)optByte;
            ItemConvert(slot, (int)optByte, (int)byteHi);

            // sub_4E38B0 pasa `*(int*)(slot+4)` (= slot->Level int) como param_6
            // a RenderItem3D → RenderObjectScreen, que extrae el level con
            // `(param_6 >> 3) & 0xF`. ItemData_FillStats(level) acaba de setear Level
            // decodificado (0-15): se pisa con el byteOpt CRUDO para preservar el shift.
        }
    }

    if (fillFlag) {
        // Equivalent of 0.52's `sub_434E60(off_46F064)` — char stat recompute.
        // We don't have a direct port; trigger CharData_RecalcStats if available.
        // (Función ya existe en UI/UI.cpp como FUN_0042xxxx; safe no-op si falta.)
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Recv_Inventory — port de 0.52 sub_404830 (opcode F3/10)
// ─────────────────────────────────────────────────────────────────────────────
//
// Layout 0.52: [C1][len][F3][10][reserved][count]{[type][level][gridX][gridY]}*count
//   stride por item = 4 bytes.
//
// Layout 0.97 (mu-emu / season-1 server):
//   [C1][len][F3][10][reserved][count]{[slotIdx][itemBytes...]}*count
//   itemBytes = 12 bytes típicamente:
//     [0]  = type (low)
//     [1]  = level | option1
//     [2]  = durability
//     [3]  = special bytes / serial
//     [4-11] = options / set / harmony / excellent
//
// Detección híbrida: si len-6 = count*4 → 0.52 layout; si = count*12 → 0.97.
// Si el server manda otro stride hacemos best-effort skip.
// ─────────────────────────────────────────────────────────────────────────────
extern "C" void __cdecl Recv_Inventory(const BYTE* Msg)
{
    if (!Msg) return;

    // Reset full inventory grid (8×8).
    {
        ITEM* g = (ITEM*)OffsetInventoryItems;
        for (int i = 0; i < 64; ++i) {
            memset(&g[i], 0, sizeof(ITEM));
            g[i].Type = -1;
        }
    }

    // Reset equipment slots in CharacterMachine.
    {
        BYTE* cm = (BYTE*)(uintptr_t)CharacterMachinePtr;
        if (cm) {
            for (int s = 0; s < 12; ++s) {
                int off = GetEquipSlotByteOffset(s);
                BYTE* slot = cm + off;
                memset(slot, 0, sizeof(ITEM));
                *(short*)slot = -1;
            }
        }
    }

    // Parse header — check both C1 and C2 framing.
    //
    // Real layout (verificado vía hex dump del server-emu del user):
    //   [C1][len][F3][10][count]{[slotIdx][typeLo][levelOpts][durability][typeHi|exc]}*count
    //   stride = 5 bytes/item, count at Msg[4] (sin byte reserved)
    //
    // Encoded item (mu-emu/Webzen 0.97D format):
    //   byte 0: type & 0xFF              ← low 8 bits del type
    //   byte 1: (level<<3) | (skill?0x80:0) | (luck?0x04:0) | (options & 0x03)
    //   byte 2: durability
    //   byte 3: ((type>>4) & 0xF0) | (excellent & 0x0F)
    bool isC2 = (Msg[0] == 0xC2);
    int  hdrLen = isC2 ? 4 : 3;                      // [C1][len][F3] = 3, [C2][len_hi][len_lo][F3] = 4
    int  totalLen = isC2
                  ? ((Msg[1] << 8) | Msg[2])
                  :  Msg[1];

    // Body starts AFTER F3 + sub-opcode byte.
    int  bodyStart  = hdrLen + 1;                    // skip sub-opcode (0x10) → Msg[4]
    BYTE count      = Msg[bodyStart];                // count at Msg[4]
    int  itemsStart = bodyStart + 1;                 // first item byte
    int  stride     = 1 + ITEM_INFO_SIZE;            // slot + item (7 bytes, 0.97.20)



    if (count == 0) return;

    for (int i = 0; i < (int)count; ++i) {
        BYTE* rec = (BYTE*)(Msg + itemsStart + i * stride);
        int slotIdx = rec[0];
        BYTE* item = rec + 1;
        if (item[0] == 0xFF)
            continue;
        InsertInventoryItem(OffsetInventoryItems, 8, 8, slotIdx, item, true);
    }

    SeedQuickPotionTypesFromInventory();

    if (SceneFlag == 5 && Hero) {
        HeroEquipWatchdog(AsCharacter(Hero));
    }

}

// ─────────────────────────────────────────────────────────────────────────────
// Inventory_Open / Inventory_Close — opcodes 0x55 / 0x54 (server-driven)
// ─────────────────────────────────────────────────────────────────────────────
//
// En 0.52:
//   sub_407BD0 (op 0x55): byte_46F378=0; byte_7A51AFE=1; dword_7A51B00=1;
//                          byte_79CD7AB=1; sub_419DF0(); dword_46F388=8;
//                          dword_46F37C=0; *(WORD*)(off_46F064+388)=999;
//   sub_407BA0 (op 0x54): clears every flag, dword_7A51B00=0
//
// En 0.97 el flag InventoryOpened está unificado con InventoryOpened (per
// nuestra refactor).  Estos handlers simplemente lo flippean.
// ─────────────────────────────────────────────────────────────────────────────
extern "C" void __cdecl Recv_InventoryOpen(const BYTE* /*Msg*/)
{
    InventoryOpened = 1;                               // InventoryOpened = true
}

extern "C" void __cdecl Recv_InventoryClose(const BYTE* /*Msg*/)
{
    InventoryOpened = 0;                               // InventoryOpened = false
}

// Item_InventoryGrid.cpp
//
// Operaciones de grilla de items que usan los paneles de inventario, baúl,
// trade y chaos mix.


// InsertWarehouseItem @ 0x004CC0E0 (~52 lines) — fills warehouse grid cells for an item
// ConvertItemType(param_2) -> get Width/Height from ItemAttribute[type].
// For each cell in WxH: set item type, grid coords, call ItemConvert.
// Stride 0x44 per cell at OffsetWarehouseItems base (LegacyWarehouseItems).
// ItemAttribute = ItemAttributeBase (ITEM_ATTRIBUTE array, stride 0x40).
void __cdecl InsertWarehouseItem(unsigned int param_1, unsigned char* param_2) {
    // ConvertItemType: item_type = param_2[0] + (param_2[3] & 0x80) * 2
    int iVar3 = (unsigned int)param_2[0] + (param_2[3] & 0x80) * 2;
    ITEM_ATTRIBUTE* pAttr = (ITEM_ATTRIBUTE*)ItemAttributeBase;

    if (iVar3 == 0xff) return;

    int iVar5 = 0;
    if (pAttr[iVar3].Height != '\0') {
        do {
            int iVar6 = 0;
            if (pAttr[iVar3].Width != '\0') {
                // Grid column of item origin (param_1 % 8)
                unsigned int uVar4 = param_1 & 0x80000007;
                if ((int)uVar4 < 0) {
                    uVar4 = (uVar4 - 1 | 0xfffffff8) + 1;
                }

                do {
                    ITEM& item = AsItem(&OffsetWarehouseItems[0])[param_1 + iVar5 * 8 + iVar6];

                    // Set item type
                    item.Type = (short)iVar3;
                    // Grid X origin
                    item.x = (BYTE)uVar4;
                    // Grid Y origin (param_1 / 8)
                    item.y = (BYTE)((int)(param_1 + ((int)param_1 >> 0x1f & 7U)) >> 3);
                    // Copy Attribute1 and Attribute2 from packet
                    item.Durability = param_2[2];
                    unsigned char attr2 = param_2[3];
                    item.Option1 = attr2;

                    // Mark first cell (0,0) with flag=1, others with 0
                    if ((iVar5 == 0) && (iVar6 == 0)) {
                        item.Key = 1;
                    } else {
                        item.Key = 0;
                    }

                    // ItemConvert — applies level/option to the ITEM slot (minimal stub body).
                    ItemConvert(&item, (int)param_2[1], (int)attr2);

                    iVar6 = iVar6 + 1;
                } while (iVar6 < (int)(unsigned int)pAttr[iVar3].Width);
            }
            iVar5 = iVar5 + 1;
        } while (iVar5 < (int)(unsigned int)pAttr[iVar3].Height);
    }
}

// SetItemGridFlag @ 0x004CC1E0 (~35 lines) — marks cells occupied/free in inventory grid
// Reads item type at (param_2 + param_1*0x44), gets Width/Height from ItemAttribute.
// Reads grid origin from offsets 0x3e (x) and 0x3f (y).
// Writes param_3 to each cell at (param_2 + 0x40 + (gx + gy*8)*0x44).
void __cdecl SetItemGridFlag(int param_1, BYTE* param_2, unsigned char param_3) {
    // 0x004CC1E0 — marks cells occupied/free in inventory grid
    // param_1 = item slot index, param_2 = inventory base ptr, param_3 = flag value to write
    ITEM* items = AsItem(param_2);
    const ITEM& item = items[param_1];
    short itemType = item.Type;
    ITEM_ATTRIBUTE* attr = (ITEM_ATTRIBUTE*)ItemAttributeBase;
    BYTE width  = attr[itemType].Width;
    BYTE height = attr[itemType].Height;
    unsigned int originX = (unsigned int)item.x;
    unsigned int originY = (unsigned int)item.y;
    unsigned int gy = originY;
    if (gy < originY + height) {
        do {
            unsigned int gx = originX;
            if (gx < originX + width) {
                ITEM* cell = items + gx + gy * 8;
                do {
                    cell->Color = param_3;
                    gx++;
                    ++cell;
                } while ((int)gx < (int)(originX + (unsigned int)width));
            }
            gy++;
        } while ((int)gy < (int)(originY + (unsigned int)height));
    }
}

// CompareItems @ 0x004CC270 (~93 lines) — compare two items for sorting
// Returns: -1 (a<b), 0 (equal), 1 (a>b), 2 (different type)
// Compares: type, level (bits 3..6), excellent bit (bit 7), option bytes, durability
int __cdecl CompareItems(short param_1, int param_2, int param_3) {
    // 0x004CC270 — Compare two items for sorting
    // Ghidra shows phantom stack params (in_stack_*) because caller pushes two full
    // 0x44-byte item records on the stack. param_1/param_2/param_3 overlap the first record.
    // The second record starts at stack offset +0x44 from param_1.
    //
    // Stack layout (from &param_1):
    //   +0x00: typeA (short), +0x04: levelA (int, bits 3..6=level, bit7=excel)
    //   +0x08: param_3 (byte at +0x09 = durability class)
    //   +0x1a: durabilityA, +0x1b: attr2A (& 0x3f = option)
    //   +0x24: extraDurA, +0x25..+0x2c: socket slots, +0x2d..+0x34: socket vals
    //   +0x44: typeB (short), +0x48: levelB, +0x4d: durability class B, etc.
    //
    // Comparison order: type → dur_class → level → excellent → option → extra_dur → sockets → durability
    // Returns: 2=different type, 0=equal, -1=a<b, 1=a>b

    unsigned char* base = (unsigned char*)&param_1;

    // Item A fields (stack offsets from Ghidra, relative to param_1 at +0x04)
    // in_stack at +0x04 means base[0], etc. Ghidra offsets are absolute stack offsets.
    // param_1 = stack+0x04, so in_stack_0000001e = base[0x1e - 0x04] = base[0x1a]
    short typeA = *(short*)(base + 0x00);              // param_1
    int   lvlIntA = *(int*)(base + 0x04);              // param_2
    unsigned char durClassA = base[0x09];               // param_3 byte 1
    unsigned char durA = base[0x1a];                    // in_stack_0000001e
    unsigned char attr2A = base[0x1b];                  // in_stack_0000001f
    unsigned char extraDurA = base[0x24];               // in_stack_00000028

    // Item B fields (0x44 bytes after item A)
    short typeB = *(short*)(base + 0x44);              // in_stack_00000048
    int   lvlIntB = *(int*)(base + 0x48);              // in_stack_0000004c
    unsigned char durClassB = base[0x4d];               // in_stack_00000051
    unsigned char durB = base[0x5e];                    // in_stack_00000062
    unsigned char attr2B = base[0x5f];                  // in_stack_00000063
    unsigned char extraDurB = base[0x68];               // in_stack_0000006c

    // Different type → incomparable
    if (typeA != typeB) return 2;

    // Different durability class → equal (no ordering)
    if (durClassA != durClassB) return 0;

    // Level (bits 3..6)
    unsigned int levelA = (lvlIntA >> 3) & 0xf;
    unsigned int levelB = (lvlIntB >> 3) & 0xf;
    if (levelA != levelB) return (levelA < levelB) ? -1 : 1;

    // Excellent bit (bit 7)
    unsigned int excelA = (lvlIntA >> 7) & 1;
    unsigned int excelB = (lvlIntB >> 7) & 1;
    if (excelA < excelB) return -1;
    if (excelA > excelB) return 1;

    // Option (attr2 & 0x3f)
    if ((attr2A & 0x3f) < (attr2B & 0x3f)) return -1;
    if ((attr2A & 0x3f) > (attr2B & 0x3f)) return 1;

    // Extra durability
    if (extraDurA < extraDurB) return -1;
    if (extraDurA > extraDurB) return 1;

    // Socket scan (slots at +0x25+i, vals at +0x2d+i for A; +0x69+i, +0x71+i for B)
    unsigned int hasSocketA = 0, hasSocketB = 0;
    unsigned char socketValA = 0, socketValB = 0;
    for (int i = 0; i < (int)(unsigned int)extraDurB; i++) {
        if (base[0x25 + i] > 0x3b && base[0x25 + i] < 0x40) {
            hasSocketA = 1;
            socketValA = base[0x2d + i];
        }
        if (base[0x69 + i] > 0x3b && base[0x69 + i] < 0x40) {
            hasSocketB = 1;
            socketValB = base[0x71 + i];
        }
    }
    if (hasSocketA < hasSocketB) return -1;
    if (socketValA < socketValB) return -1;
    if (hasSocketA != hasSocketB && socketValA != socketValB) return 1;

    // Durability
    int result = 0;
    if (durA < durB) result = -1;
    if (durA <= durB) return result;
    return 1;
}

// IDA: sub_4CC3C0 (0x004CC3C0).  No ordena nada: marca los items de un pool
// del trade (32 celdas) contra el historial de items valiosos (TradeItemList,
// 32 entradas).  Si un item es PEOR que uno del historial del mismo tipo, su
// footprint queda en 99 (color de advertencia) y TradeConfirmLatch = 1; si es igual
// o mejor, en 1.  Los tipos que empataron (resultado 0) vuelven a 1 en todas
// sus celdas al final.
extern "C" int __cdecl Item_CompareForTradeHistory(const BYTE* p, const BYTE* n);
void __cdecl SortInventory(short* param_1) {
    BYTE* const pool = (BYTE*)param_1;
    TradeConfirmLatch = 0;                                   // 0x07EAA0E8
    for (int i = 0; i < 32; ++i)
        pool[i * 68 + 64] = 1;

    int tied[10];                                       // char v19[40]
    int tiedCount = 0;
    const BYTE* const history = (const BYTE*)&TradeItemList[0];

    for (int slot = 0; slot < 32; ++slot) {
        const BYTE* item = pool + slot * 68;
        if (*(const short*)item == -1 || *(const DWORD*)(item + 56) == 0)
            continue;
        for (int h = 0; h < 32; ++h) {
            const BYTE* entry = history + h * 68;
            if (*(const short*)entry == -1 || *(const short*)entry != *(const short*)item)
                continue;
            const int r = Item_CompareForTradeHistory(entry, item);
            if (r == 1) {                               // peor que el historial
                TradeConfirmLatch = 1;
                SetItemGridFlag(slot, pool, 99);
                continue;
            }
            if (r == 0 && tiedCount < 10)               // el original no acota
                tied[tiedCount++] = *(const short*)entry;
            SetItemGridFlag(slot, pool, 1);
            break;
        }
    }

    if (tiedCount > 0) {
        TradeConfirmLatch = 0;
        for (int t = 0; t < tiedCount; ++t)
            for (int i = 0; i < 32; ++i) {
                const BYTE* item = pool + i * 68;
                if (*(const short*)item != -1 && *(const short*)item == tied[t] &&
                    *(const DWORD*)(item + 56) != 0)
                    SetItemGridFlag(i, pool, 1);
            }
    }
}

// CheckInventorySpace @ 0x004D5D70 (~66 lines) — check if picked item fits at position
// Returns 1 in low byte if space available, 0 otherwise.
// Also handles stackable item merging (arrows 0x1bf..0x1c8, potions 0x87/0x8f).
unsigned long long __cdecl CheckInventorySpace(int p1, int p2, unsigned short* p3, int p4, int p5) {
    // 0x004D5D70 — Check if the currently picked item fits at the mouse grid position
    // p1 = screen offset X (inventory panel left), p2 = screen offset Y (inventory panel top)
    // p3 = inventory array base (short*, stride 0x22 words = 0x44 bytes)
    // p4 = grid width, p5 = grid height
    //
    // Uses PickedItemData (pPickedItem type), ItemAttributeBase (ItemAttribute base) to get item Width/Height.
    // Converts MouseX/MouseY to grid coords using 0.05f and HalfScale scale factors.
    // Returns low byte=1 if space available, 0 otherwise.
    // Also handles stackable item merging (arrows 0x1bf..0x1c8, potions 0x87/0x8f).


    // Get picked item dimensions from ItemAttribute table
    short pickedType = *(short*)PickedItemData;
    uintptr_t attrBase = (int)pickedType * 0x40 + ItemAttributeBase;
    unsigned int itemW = (unsigned int)*(unsigned char*)(attrBase + 0x20);  // Width
    unsigned int itemH = (unsigned int)*(unsigned char*)(attrBase + 0x21);  // Height

    // Sanity-clamp itemW/itemH — if even with restore the read is bogus,
    // bail safely instead of looping over garbage cell counts.
    if (itemW == 0 || itemW > 8 || itemH == 0 || itemH > 8) {
        return 0;
    }

    // Convert mouse position to grid coords
    // gridX = ftol((MouseX - p1) * 0.05f * HalfScale - ... + HalfScale)
    // From assembly: FILD(MouseX - p1), FMUL(0.05f), FILD(itemW), FMUL(HalfScaleBits), FSUB, FADD(HalfScaleBits)
    int gridX = (int)((float)(MouseX - p1) * 0.05f - (float)itemW * HalfScale + HalfScale);
    int gridY = (int)((float)(MouseY - p2) * 0.05f - (float)itemH * HalfScale + HalfScale);

    // Count empty cells in the item's footprint
    int emptyCount = 0;
    if (gridY < (int)(gridY + itemH)) {
        int rowOffset = gridY * p4;
        int gy = gridY;
        do {
            int gx = gridX;
            if (gridX < (int)(itemW + gridX)) {
                do {
                    if (gx >= 0 && gy >= 0 && gx < p4 && gy < p5) {
                        // Check if cell is empty (-1)
                        BYTE* cell = (BYTE*)p3 + (rowOffset + gx) * 0x44;
                        // IDA sub_4D5D70 L47 mira UNICAMENTE el Type para decidir si la celda está
                        // libre:
                        //     if ( a3[34 * v13 + 34 * v14] == -1 )  ++v20;
                        // No usar Key: AddItemToGrid deja Key=0 en las celdas NO primarias de un item
                        // multi-celda. El campo Key solo gatea el RENDER (sub_4E38B0 L60).
                        if (*(short*)cell == -1) {
                            emptyCount++;
                        }
                    }
                    gx++;
                } while (gx < (int)(itemW + gridX));
            }
            gy++;
            rowOffset += p4;
        } while (gy < (int)(itemH + gridY));
    }

    // All cells empty → item fits
    if (emptyCount == (int)(itemH * itemW)) {
        return 1;  // success (low byte = 1)
    }

    // Check for stackable item merging (only in main inventory)
    // (Pool aliases declared at file scope above.)
    if (p3 == (unsigned short*)&OffsetInventoryItems[0]) {
        if (gridX < 0 || gridY < 0 || gridX >= p4 || gridY >= p5) {
            return 0;
        }
        int cellIdx = gridY * p4 + gridX;
        int cellType = (int)*(short*)((char*)OffsetInventoryItems + cellIdx * 0x44);
        int picked = (int)*(short*)PickedItemData;

        if (picked == cellType) {
            // Arrows (0x1bf < type < 0x1c9) stack with same range
            if (picked > 0x1bf && picked < 0x1c9 && cellType > 0x1bf && cellType < 0x1c9) {
                return 1;
            }
            // Potions (0x87 or 0x8f) stack if same type and same level
            if ((picked == 0x87 || picked == 0x8f) &&
                (cellType == 0x87 || cellType == 0x8f)) {
                int cellLevel = (*(int*)((char*)OffsetInventoryItems + cellIdx * 0x44 + 4) >> 3) & 0xf;
                int pickedLevel = ((int)PickedItemLevel >> 3) & 0xf;
                if (pickedLevel == cellLevel) {
                    return 1;
                }
            }
            // DESVIACION (DLL ItemStack.cpp CanInsertItem): los apilables del
            // server (F3/E3) del mismo nivel; el server suma en InventoryAddItemStack.
            const int cellLevel = (*(int*)((char*)OffsetInventoryItems + cellIdx * 0x44 + 4) >> 3) & 0xf;
            const int pickedLevel = ((int)PickedItemLevel >> 3) & 0xf;
            if (cellLevel == pickedLevel && ItemStack_GetMaxStack(picked, pickedLevel) != 0) {
                return 1;
            }
        }
    }

    return 0;  // doesn't fit
}

// FindEmptySlot @ 0x004D5F20 (~62 lines) — search for empty rectangular area from bottom-right
// Scans grid from (maxH-itemH, maxW-itemW) upward/leftward for a W*H block of -1 cells.
int __cdecl FindEmptySlot(int param_1, const BYTE* param_2, int param_3, int param_4) {
    // 0x004D5F20 — Search for empty rectangular area from bottom-right
    // param_1 = item type index (for Width/Height from ItemAttribute)
    // param_2 = inventory base pointer (short*, stride 0x44 bytes)
    // param_3 = grid width, param_4 = grid height
    // Returns low byte=1 if found, 0 otherwise.


    uintptr_t attrBase = param_1 * 0x40 + ItemAttributeBase;
    unsigned int itemH = (unsigned int)*(unsigned char*)(attrBase + 0x21);  // Height
    unsigned int itemW = (unsigned int)*(unsigned char*)(attrBase + 0x20);  // Width
    if (itemW == 0 || itemW > 8 || itemH == 0 || itemH > 8) {
        return 0;
    }

    // Scan from bottom-right corner upward/leftward
    int startY = param_4 - (int)itemH;
    if (startY < 0) return 0;

    int rowBase = startY * param_3;
    do {
        int gx = param_3 - (int)itemW;
        if (gx >= 0) {
            const BYTE* pCell = param_2 + (rowBase + gx) * 0x44;
            do {
                if (*(const short*)pCell == -1) {
                    // Check if full W*H block is empty
                    int ry = 0;
                    const BYTE* pRow = pCell;
                    bool fits = true;
                    if (itemH != 0) {
                        do {
                            int rx = 0;
                            const BYTE* pCol = pRow;
                            if (itemW != 0) {
                                do {
                            // IDA 0x004D5F20 only tests the item sentinel.  The
                            // former +0x38 condition belongs to a different UI
                            // occupancy convention and made Action's pickup gate
                            // accept partially occupied inventory rectangles.
                            if (*(const short*)pCol != -1) {
                                        fits = false;
                                        goto next_cell;
                                    }
                                    rx++;
                                    pCol += 0x44;
                                } while (rx < (int)itemW);
                            }
                            ry++;
                            pRow += param_3 * 0x44;
                        } while (ry < (int)itemH);
                    }
                    if (fits) return 1;  // found empty space
                }
next_cell:
                gx--;
                pCell -= 0x44;  // move left one cell
            } while (gx >= 0);
        }
        startY--;
        rowBase -= param_3;
    } while (startY >= 0);

    return 0;  // no space found
}

// FindEmptySlotNearMouse @ 0x004D6020 (~69 lines) — search outward from cursor position
// Spirals outward from mouse grid pos, checking W*H blocks of empty cells.
// Updates MouseX/MouseY globals on success.

// CalculateInventoryValue @ 0x004DF330 (~65 lines) — sum item values in inventory grid
// Iterates grid rows*cols, calls ItemValue for each non-empty slot.
// Special items: 0x1cd=100k, 0x1ce=70k, 399=40k, 0x1d0/0x1d6=450k zen.
long long __fastcall CalculateInventoryValue(int p1, unsigned int p2, short* p3, int p4, int p5) {
    // 0x004DF330 — Sum item values in inventory grid
    // p1 = unused (fastcall ECX), p2 = unused (fastcall EDX, but reused as temp)
    // p3 = inventory base (short*, stride 0x22 words = 0x44 bytes)
    // p4 = columnas de la grilla; p5 = cantidad de filas, no una dirección.
    //
    // Special currency items: 0x1cd=100k, 0x1ce=70k, 0x18f(399)=40k, 0x1d0/0x1d6=450k zen.
    // For regular items, calls Item_CalculateValue(item_ptr, 0) to get sell value.
    // Returns total value as long long. If item 0x18f (399) is present, returns value in EAX;
    // otherwise returns 0.

    (void)p1;

    short* pRow = p3;
    int totalValue = 0;
    bool hasItem399 = false;
    int rows = p5;

    if (rows <= 0) {
        return 0;  // no rows
    }

    int rowStride = p4 * 0x22;  // stride per row in shorts (p4 cells * 0x44 bytes / 2)

    do {
        int cols = p4;
        short* pCell = pRow;
        if (cols > 0) {
            do {
                short itemType = *pCell;
                if (itemType != -1) {
                    int durability = *(int*)(pCell + 0x1c);  // offset +0x38 bytes = +0x1c shorts
                    if (durability > 0) {
                        if (itemType == ITEM_JEWEL_BLESS) {
                            totalValue += 100000;
                        } else if (itemType == ITEM_JEWEL_SOUL) {
                            totalValue += 70000;
                        } else if (itemType == ITEM_JEWEL_CHAOS) {  // 399
                            totalValue += 40000;
                        } else if (itemType == ITEM_JEWEL_LIFE) {
                            totalValue += 450000;
                        } else if (itemType == ITEM_JEWEL_CREATION) {
                            totalValue += 450000;
                        } else {
                            // ItemValue(item, sellMode=0).
                            int itemVal = Item_CalculateValue((void*)pCell, 0);
                            totalValue += itemVal;
                            (void)durability;
                        }
                        if (*pCell == ITEM_JEWEL_CHAOS) {  // 399
                            hasItem399 = true;
                        }
                    }
                }
                cols--;
                pCell += 0x22;  // next cell (0x44 bytes)
            } while (cols != 0);
        }
        pRow += rowStride;
        rows--;
    } while (rows != 0);

    if (hasItem399) {
        return (long long)totalValue;
    }
    return 0;
}

// Item_InventoryRender.cpp
//
// Pases de render del inventario y del equipo.

// InventoryColor @ 0x004E2420 (~38 lines) — sets GL color by item Color field
void __cdecl InventoryColor(ITEM* p) {
    if (!p) return;
    switch (p->Color) {
    case 0:  Gfx::Color3f(1.0f, 1.0f, 1.0f); return;        // white (normal)
    case 1:  Gfx::Color3f(0.8f, 0.8f, 0.8f); return;         // light gray
    case 2:  Gfx::Color3f(0.6f, 0.7f, 1.0f); return;         // blue (magic)
    case 3:
    case 99: Gfx::Color3f(1.0f, 0.2f, 0.1f); break;          // red (excellent)
    case 4:  Gfx::Color3f(0.5f, 1.0f, 0.6f); return;         // green (set)
    case 5:  Gfx::Color4f(0.8f, 0.7f, 0.0f, 1.0f); return;   // gold
    case 6:  Gfx::Color4f(0.8f, 0.5f, 0.0f, 1.0f); return;   // orange
    case 7:  Gfx::Color4f(0.8f, 0.3f, 0.3f, 1.0f); return;   // pink
    case 8:  Gfx::Color4f(1.0f, 0.0f, 0.0f, 1.0f); return;   // bright red
    }
    // IDA 0x4E2420: el `default` sale sin tocar el color.  Aca habia un
    // glColor3f(1,1,1) que, ademas, pisaba el rojo del case 3/99 (que hace
    // `break`): por eso la silueta roja de "no entra" no se veia nunca.
}

static int GetEquipmentSlotOffsetBytes(int index)
{
    if (index < EQUIPMENT_WEAPON_RIGHT || index > EQUIPMENT_RING_LEFT)
        return -1;
    return 536 + 68 * index;
}

// Los 12 slots de equipo viven sólo en `CharacterMachine + 536 + 68*slot`;
// `OffsetInventoryItems` es el pool del grid 8×8 (índice de celda = slot - 12),
// no sirve como fallback para los wear slots.
static ITEM* GetEquippedInventoryItem(int /*index*/)
{
    return nullptr;
}

static ITEM* GetCharacterMachineEquipItem(int index)
{
    if (!CharacterMachine) return nullptr;
    if (index < EQUIPMENT_WEAPON_RIGHT || index > EQUIPMENT_RING_LEFT)
        return nullptr;
    return (ITEM*)((BYTE*)CharacterMachine + 536 + 68 * index);
}

static ITEM* GetCharacterMachineSlotAtOffset(int byteOffset)
{
    if (!CharacterMachine) return nullptr;
    return (ITEM*)((BYTE*)CharacterMachine + byteOffset);
}

static ITEM* GetCharacterMachineEquipSlotByIndex(int slotIdx)
{
    if (!CharacterMachine) return nullptr;
    if (slotIdx < EQUIPMENT_WEAPON_RIGHT || slotIdx > EQUIPMENT_RING_LEFT)
        return nullptr;
    return (ITEM*)((BYTE*)CharacterMachine + 536 + 68 * slotIdx);
}

static ITEM* GetCharacterMachineValidEquipSlot(int slotIdx, bool requireGate)
{
    if (CharacterMachine) {
        ITEM* cm = GetCharacterMachineEquipSlotByIndex(slotIdx);
        if (cm && cm->Type != -1) {
            if (!requireGate || *(DWORD*)((BYTE*)cm + 56) > 0) {
                return cm;
            }
        }
    }
    return nullptr;
}

static bool IsCharacterMachineEquipPointer(const ITEM* slot)
{
    if (!slot || !CharacterMachine) {
        return false;
    }
    const BYTE* p = (const BYTE*)slot;
    const BYTE* base = (const BYTE*)CharacterMachine + 536;
    const BYTE* end = base + 68 * 12;
    return p >= base && p < end;
}

static bool IsVisualEquipSlotOccupied(const ITEM* slot)
{
    if (!slot || slot->Type == -1) {
        return false;
    }
    if (slot->Key > 0) {
        return true;
    }
    if (slot->Durability > 0) {
        return true;
    }
    if (*(const DWORD*)((const BYTE*)slot + 56) > 0) {
        return true;
    }
    return false;
}

static ITEM* GetPanelEquipmentSourceItem(int slotIdx)
{
    ITEM* cm = GetCharacterMachineValidEquipSlot(slotIdx, true);
    if (cm) {
        return cm;
    }

    ITEM* inv = GetEquippedInventoryItem(slotIdx);
    if (IsVisualEquipSlotOccupied(inv)) {
        return inv;
    }

    if (CharacterMachine) {
        cm = GetCharacterMachineEquipSlotByIndex(slotIdx);
        if (IsVisualEquipSlotOccupied(cm)) {
            return cm;
        }
    }
    return inv;
}

static void SetEquipmentSlotPlaceholderColorForIndex(int slotIdx)
{
    ITEM* slot = GetPanelEquipmentSourceItem(slotIdx);
    if (IsVisualEquipSlotOccupied(slot)) {
        InventoryColor(slot);
    } else {
        Gfx::Color3f(1.0f, 1.0f, 1.0f);
    }
}

// RenderEquipmentBox @ 0x004E25A0 — port FIEL desde IDA.
//
// Renders los slot decoration backgrounds (placeholder icons como helmet
// outline, weapon outline, etc.) en la INVENTORY panel. Cada slot dibuja
// un bitmap a la posición correcta. Las posiciones y texturas vienen del
// IDA decompile de RenderEquipmentBox, como literales.
//
// Layout verificado contra IDA (mismas posiciones que RenderEquipment3D):
//   byte 1080 → (15, 46)   40×40   tex 275  (Pendant)
//   byte 1012 → (115, 46)  60×40   tex 274  (Wings)
//   byte 672  → (75, 46)   40×40   tex 263  (Helmet, skip if class==3)
//   byte 740  → (75, 89)   40×60   tex 264  (Armor)
//   byte 808  → (75, 152)  40×40   tex 265  (Pants/Boots — bottom-CENTER)
//   byte 536  → (15, 89)   40×60   tex 266  (WeaponL)
//   byte 604  → (134, 89)  40×60   tex 276  (WeaponR)
//   byte 876  → (15, 152)  40×40   tex 267  (Gloves — bottom-LEFT)
//   byte 944  → (134, 152) 40×40   tex 268  (Boots — bottom-RIGHT)
//   byte 1148 → (55, 89)   20×20   tex 269  (Ring1)
//   byte 1216 → (55, 152)  20×20   tex 270  (Ring2)
//   byte 1284 → (115, 152) 20×20   tex 270  (Necklace, same tex as Ring2)
void __stdcall RenderEquipmentBox(void) {
    EnableAlphaTest(true);

    float sx = (float)(int)InventoryStartX;  // InventoryStartX
    float sy = (float)(int)InventoryStartY;  // InventoryStartY
    float rowTop = sy + EquipSlotYTop;
    float rowMid = sy + EquipSlotYMid;
    float rowBottom = sy + EquipSlotYBottom;
    float colLeft = sx + 15.0f;
    float colRing = sx + EquipSlotRingX;
    float colBody = sx + EquipSlotXBody;
    float colPendant = sx + 115.0f;
    float colRight = sx + EquipSlotXRight;

    // Helper/Pet slot 8.
    SetEquipmentSlotPlaceholderColorForIndex(8);
    GL_DrawTexture(0x113, colLeft, rowTop, 40.0f, 40.0f, 0.0f, 0.0f, 0.625f, 0.625f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(7);
    GL_DrawTexture(0x112, colPendant, rowTop, 60.0f, 40.0f, 0.0f, 0.0f, 0.9375f, 0.625f, 1, 1);

    // Per IDA RenderEquipmentBox (0x4E25A0 L178), el gate es el byte de clase:
    //     if ( (*(BYTE *)(CharacterAttribute + 11) & 7) != 3 )
    // Mismo campo que usa RenderEquipment3D para saltear el ITEM del casco.
    if (!CharacterAttribute ||
        ((*(BYTE*)((BYTE*)CharacterAttribute + 11)) & 7) != 3) {
        SetEquipmentSlotPlaceholderColorForIndex(2);
        GL_DrawTexture(0x107, colBody, rowTop, 40.0f, 40.0f, 0.0f, 0.0f, 0.625f, 0.625f, 1, 1);
    }

    // La caja va en +89 y el item se dibuja 10 px más arriba dentro de ella:
    //   RenderEquipmentBox  (0x4E25A0 L248-252): `v57 = v49 + 89.0;`
    //                                            RenderBitmap(264, v56, v57, 40, 60)
    //   RenderEquipment3D   (0x4E3100):          `syc = v45 + 89.0 - 10.0;`
    // El -10 (`10.0f`) es del ITEM (RenderEquipmentPart3D), no del recuadro.
    SetEquipmentSlotPlaceholderColorForIndex(3);
    GL_DrawTexture(0x108, colBody, rowMid, 40.0f, 60.0f, 0.0f, 0.0f, 0.625f, 0.9375f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(4);
    GL_DrawTexture(0x109, colBody, rowBottom, 40.0f, 40.0f, 0.0f, 0.0f, 0.625f, 0.625f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(0);
    GL_DrawTexture(0x10A, colLeft, rowMid, 40.0f, 60.0f, 0.0f, 0.0f, 0.625f, 0.9375f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(1);
    GL_DrawTexture(0x114, colRight, rowMid, 40.0f, 60.0f, 0.0f, 0.0f, 0.625f, 0.9375f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(5);
    GL_DrawTexture(0x10B, colLeft, rowBottom, 40.0f, 40.0f, 0.0f, 0.0f, 0.625f, 0.625f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(6);
    GL_DrawTexture(0x10C, colRight, rowBottom, 40.0f, 40.0f, 0.0f, 0.0f, 0.625f, 0.625f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(9);
    GL_DrawTexture(0x10D, colRing, rowMid, 20.0f, 20.0f, 0.0f, 0.0f, 0.625f, 0.625f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(10);
    GL_DrawTexture(0x10E, colRing, rowBottom, 20.0f, 20.0f, 0.0f, 0.0f, 0.625f, 0.625f, 1, 1);

    SetEquipmentSlotPlaceholderColorForIndex(11);
    GL_DrawTexture(0x10E, colPendant, rowBottom, 20.0f, 20.0f, 0.0f, 0.0f, 0.625f, 0.625f, 1, 1);

    Gfx::Color3f(1.0f, 1.0f, 1.0f);
}

// RenderEquipmentPart3D @ 0x004E2E40 (~201 lines) — renders one 3D equipment piece
void __cdecl RenderEquipmentPart3D(int Index, float sx, float sy, float Width, float Height) {
    if (Index < EQUIPMENT_WEAPON_RIGHT || Index > EQUIPMENT_RING_LEFT) return;

    ITEM* src = GetPanelEquipmentSourceItem(Index);
    if (!IsVisualEquipSlotOccupied(src)) return;

    if (IsCharacterMachineEquipPointer(src)) {
        int itemType = (int)src->Type;
        int level = *(int*)((BYTE*)src + 4);
        unsigned int option = *(unsigned char*)((BYTE*)src + 27);
        RenderItem3D(sx, sy, Width, Height, itemType, level, (int)option, 0, false);
    } else {
        RenderItem3D(sx, sy, Width, Height,
                     (int)src->Type, src->Level, src->Option1,
                     0, false);
    }
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
}

// RenderEquipment3D @ 0x004E3100 — port FIEL desde IDA decompile.
//
// Layout en CharacterMachine (byte offsets verificados contra IDA + capturas
// del cliente original):
//   536  WeaponL    (15, 89)  40×60
//   604  WeaponR    (134,89)  40×60
//   672  HELMET     (75, 46)  40×40
//   740  Armor      (75, 79)  40×60   ← y = 89-10 = 79
//   808  PANTS      (75,152)  40×40
//   876  GLOVES     (15,152)  40×40
//   944  BOOTS      (134,152) 40×40
//   1012 Wings      (115,46)  60×40
//   1080 PENDANT/Pet (15, 46) 40×40
//   1148 Ring1      (55, 89)  20×20   via RenderEquipmentPart3D(9)
//   1216 Ring2      (55,152)  20×20   via RenderEquipmentPart3D(10)
//   1284 Necklace   (115,152) 20×20   via RenderEquipmentPart3D(11)
//
// Cada ITEM (68 bytes) en CM:
//   +0  Type (short),  +4 Level (DWORD),  +27 Option (byte),  +56 Durability (int)
void __stdcall RenderEquipment3D(void) {
    if (!CharacterAttribute) return;

    float sx = (float)(int)InventoryStartX;
    float sy = (float)(int)InventoryStartY;
    float rowTop = sy + EquipSlotYTop;
    float rowMid = sy + EquipSlotYMid;
    float rowBottom = sy + EquipSlotYBottom;
    float colLeft = sx + 15.0f;
    float colRing = sx + EquipSlotRingX;
    float colBody = sx + EquipSlotXBody;
    float colPendant = sx + 115.0f;
    float colRight = sx + EquipSlotXRight;

    InventoryColor(GetPanelEquipmentSourceItem(8));
    RenderEquipmentPart3D(8, colLeft, rowTop, 40.0f, 40.0f);

    InventoryColor(GetPanelEquipmentSourceItem(7));
    RenderEquipmentPart3D(7, colPendant, rowTop, 60.0f, 40.0f);

    if (((*(BYTE*)((BYTE*)CharacterAttribute + 11)) & 7) != 3) {
        InventoryColor(GetPanelEquipmentSourceItem(2));
        RenderEquipmentPart3D(2, colBody, rowTop, 40.0f, 40.0f);
    }

    InventoryColor(GetPanelEquipmentSourceItem(3));
    RenderEquipmentPart3D(3, colBody, rowMid - 10.0f, 40.0f, 60.0f);

    InventoryColor(GetPanelEquipmentSourceItem(4));
    RenderEquipmentPart3D(4, colBody, rowBottom, 40.0f, 40.0f);

    InventoryColor(GetPanelEquipmentSourceItem(0));
    RenderEquipmentPart3D(0, colLeft, rowMid, 40.0f, 60.0f);

    InventoryColor(GetPanelEquipmentSourceItem(1));
    RenderEquipmentPart3D(1, colRight, rowMid, 40.0f, 60.0f);

    InventoryColor(GetPanelEquipmentSourceItem(5));
    RenderEquipmentPart3D(5, colLeft, rowBottom, 40.0f, 40.0f);

    InventoryColor(GetPanelEquipmentSourceItem(6));
    RenderEquipmentPart3D(6, colRight, rowBottom, 40.0f, 40.0f);

    InventoryColor(GetPanelEquipmentSourceItem(9));
    RenderEquipmentPart3D(9, colRing, rowMid, 20.0f, 20.0f);

    InventoryColor(GetPanelEquipmentSourceItem(10));
    RenderEquipmentPart3D(10, colRing, rowBottom, 20.0f, 20.0f);

    InventoryColor(GetPanelEquipmentSourceItem(11));
    RenderEquipmentPart3D(11, colPendant, rowBottom, 20.0f, 20.0f);

    Gfx::Color3f(1.0f, 1.0f, 1.0f);
}

// RenderItemsBoxes vive en Render/HUD_Pass6.cpp.

// RenderItems3D @ 0x004E38B0 (~130 lines) — render 3D item models in inventory grid
// For each non-empty cell: call RenderItem3D with item dimensions from ItemAttribute.
// If MixItems + _MixState active (1..0x32): render sparkle effects (textures 0x4ce/0x4cf/0x47e).
// Also renders "new item" cyan glow for items marked Color=='c'.
void __cdecl RenderItems3D(float p1, float p2, short* p3, int p4, int p5, char p6) {
    // 0x004E38B0 — Render 3D item models in inventory grid
    // p1=posX, p2=posY, p3=inventory array (short*, stride 0x22 words=0x44 bytes)
    // p4=gridWidth, p5=gridHeight, p6=mode (0=normal 3D render, 1=show arrow count + mix sparkles)
    // ItemAttribute = (ITEM_ATTRIBUTE*)ItemAttributeBase, stride 0x40
    // 20.0f = cell size (20.0f), ArrowCountOffsetX = arrow count X offset
    // OffsetMixItems = ChaosMixItems, MixState = MixState
    // Inventory = LegacyInventory, WorldTime = WorldTime
    // TradeInventoryStartX = TradeInventoryStartX, TradeInventoryStartY = TradeInventoryStartY

    ITEM_ATTRIBUTE* itemAttr = (ITEM_ATTRIBUTE*)ItemAttributeBase;

    if (p5 > 0) {
        int yOff = 0;
        short* rowPtr = p3;
        for (int row = 0; row < p5; row++) {
            if (p4 > 0) {
                int xOff = 0;
                float y = (float)yOff + p2;
                short* cellPtr = rowPtr;
                for (int col = 0; col < p4; col++) {
                    ITEM* cell = (ITEM*)cellPtr;
                    short itemType = cell->Type;
                    float x = (float)xOff + p1;
                    bool primaryOccupied =
                        (itemType != -1 &&
                         (int)cell->Key > 0 &&
                         (int)cell->x == col &&
                         (int)cell->y == row);
                    if (primaryOccupied) {
                        if (0 < (int)cell->Key) {
                            int idx = (int)itemType;
                            RenderItem3D(x, y,
                                (float)itemAttr[idx].Width * 20.0f,
                                (float)itemAttr[idx].Height * 20.0f,
                                idx, cell->Level,
                                (unsigned int)cell->Option1,
                                (int)cell->byColorState, false);

                            if (p6 != '\0' && itemType > 0x1bf && itemType < 0x1c9 &&
                                cell->Durability > 1) {
                                Gfx::Color3f(1.0f, 0.9f, 0.7f);
                                RenderNumber2D(x + ArrowCountOffsetX, y,
                                    (unsigned int)cell->Durability, 9.0f, 10.0f);
                            }
                        }
                        // Mix sparkle effects when mixing
                        if (p6 != '\0' && p3 == (short*)&ChaosMixItems &&
                            MixState > 0 && MixState < 0x33) {
                            EnableAlphaBlend();
                            unsigned int r1 = rand();
                            unsigned int rMod = r1 & 0x80000003;
                            if ((int)rMod < 0) rMod = (rMod - 1 | 0xfffffffc) + 1;
                            float colorG = (float)(int)(rMod + 4) * 0.1f;
                            int r2 = rand();
                            float colorR = (float)(r2 % 6 + 6) * 0.1f;
                            // random offset size
                            int r3 = rand();
                            float sparkSize = (float)(r3 % 10) + 5.0f;
                            int r4 = rand();
                            float fx = (float)(r4 % 0x14) + x;
                            int r5 = rand();
                            float fy = (float)(r5 % 0x14) + y;
                            float mixRot = (float)((long long)WorldTime % 100) * 20.0f;
                            Gfx::Color3f(colorR, colorG, 0.2f);
                            GL_DrawRotatedRect(0x4ce, fx, fy, sparkSize, sparkSize, 0);
                            GL_DrawRotatedRect(0x4ce, fx, fy, sparkSize, sparkSize, mixRot);
                            GL_DrawRotatedRect(0x4cf, fx, fy, sparkSize * 3.0f, sparkSize * 3.0f, mixRot);
                            GL_DrawRotatedRect(0x47e, fx, fy, sparkSize * ItemVelDecay, sparkSize * ItemVelDecay, 0);
                            GL_ResetState();  // DisableAlphaBlend
                        }
                    }
                    cellPtr += 0x22;  // stride 0x44 bytes
                    xOff += 0x14;     // 20 pixels per cell
                }
            }
            yOff += 0x14;
            rowPtr += 0x22 * p4;
        }
    }

    // "New item" cyan glow: scan Inventory array for items with Color=='c' (0x63)
    if (p3 == (short*)&LegacyInventory) {
        short* scanPtr = (short*)&LegacyInventory;
        for (int s = 0; s < 64; s++) {
            ITEM* cell = (ITEM*)scanPtr;
            if (cell->Type != -1 && (int)cell->Key > 0 &&
                (int)cell->x == (s % 8) && (int)cell->y == (s / 8) &&
                cell->Color == 'c') {
                Gfx::Color3f(0.0f, 1.0f, 1.0f);
                float glowX = (float)((unsigned int)cell->x * 0x14)
                              + (float)TradeInventoryStartX + 15.0f;
                float sinVal = (float)sin((double)((float)WorldTime * 0.015f));
                float glowY = (float)((unsigned int)cell->y * 0x14)
                              + (float)TradeInventoryStartY + MoveJointTrigScale1 + sinVal + 5.0f;
                GL_DrawTexture(9, glowX, glowY, 24.0f, 24.0f, 0.0f, 0.4f, 1.0f, 1.0f, 1, 1);
                Gfx::Color3f(1.0f, 1.0f, 1.0f);
                // Text rendering for new item label — simplified
                // (original uses SelectObject, RenderText with bold font)
            }
            scanPtr += 0x22;
        }
    }

    // Advance MixState counter
    if (MixState > 1) {
        MixState = MixState + 1;
    }
}

void ItemMaterials_PrepareEquipmentUi() {
    if (!CharacterAttribute) return;
    const int order[]={8,7,2,3,4,0,1,5,6,9,10,11};
    for (int index:order) {
        if (index==2 && ((*(BYTE *)((BYTE *)CharacterAttribute+11))&7)==3) continue;
        ITEM *item=GetPanelEquipmentSourceItem(index);
        if (IsVisualEquipSlotOccupied(item)) MaterialVisuals_PrepareUiItem(item->Type,item->Level);
    }
}

extern void __cdecl operator_delete(void* ptr);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif

#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif


// InsertInventoryItem @ 0x004CC660 — InsertInventoryItem(ITEM* Inv, int Width,
//   int Height, int Index, BYTE* Item, bool First)  (1945 bytes, IDA).
//
// IDA decomp ships with a `// local variable allocation has failed` warning,
// so the visible body is mostly the anti-tamper hash-table tail (CharacterMachine
// ref-count + XOR encrypt around `First` branch). The actual grid-placement
// core was lost in the decompile — but cross-referencing the call sites
// (Net_Process.cpp cases 0x22 / 0x32 / 0x39 / F3-14) plus the parallel 0.52
// port `AddItemToGrid` in Item_Inventory.cpp gives us the real semantics:
//
//   - Convert item type (Item[0] + 2*(Item[3] & 0x80)). Skip if 0xFF (empty).
//   - Look up width/height from ItemAttribute. For 0.97 we accept the
//     simplification of 1×1 placement when ItemAttribute table is unavailable.
//   - Compute slot offset: (Index * sizeof(ITEM_RAW)) within the inventory
//     buffer. ITEM_RAW stride is 0x44 (= 68 bytes) per the binary format that
//     server emits in opcode 0x22 / 0x32 / 0xF3-14.
//   - Copy 12 bytes of raw item data into the slot (lo mismo que hace
//     Net_Process.cpp para el case 0x22).
//   - If `First==false`, bump CharacterMachine hash-table ref count (anti-
//     tamper, no-op per project policy).
//
// Las copias inline de Net_Process siguen igual; esta es la entrada con el
// nombre y la firma de IDA (grid W/H + flag First).
extern "C" int __cdecl ConvertItemType(BYTE* Item);  // declared above
extern "C" void __cdecl AddItemToGrid(BYTE* gridBase, int gridW, int gridH,
                                      int slotIdx, int type, int level,
                                      BYTE optByte, BYTE fillFlag, BYTE durability, BYTE byteHi, BYTE extByte);
extern "C" BYTE OffsetInventoryItems[];
// IDA: InsertInventoryItem (0x004CC660)
extern "C" void __cdecl InsertInventoryItem(BYTE* Inv, int Width, int Height,
                                            int Index, BYTE* Item, bool First)
{
    if (!Inv || !Item) return;
    bool isMainInventory = (Inv == &OffsetInventoryItems[0]);
    auto clear_slot = [&](int slotIndex) {
        if (slotIndex < 0) return;
        if (isMainInventory && slotIndex < 12) {
            // Los 12 wear slots NO tienen espejo en `OffsetInventoryItems` (ese pool es el
            // grid 8x8): viven en `CharacterMachine + 536 + 68*slot`.
            static const int kEquipOffsets[12] = {
                536, 604, 672, 740, 808, 876, 944, 1012, 1080, 1148, 1216, 1284
            };
            if (CharacterMachinePtr) {
                BYTE* wear = (BYTE*)(uintptr_t)CharacterMachinePtr + kEquipOffsets[slotIndex];
                memset(wear, 0, 0x44);
                *(short*)wear = (short)0xFFFF;
                *(int*)(wear + 56) = -1;      // Key: mismo estado que deja el F3/10
            }
            return;
        }

        int cellIndex = isMainInventory ? (slotIndex - 12) : slotIndex;
        if (cellIndex < 0 || cellIndex >= Width * Height) return;

        BYTE* slot = Inv + cellIndex * 0x44;
        short oldType = *(short*)slot;
        if (oldType == (short)0xFFFF || oldType < 0) return;

        BYTE ox = AsItem(slot)->x;
        BYTE oy = AsItem(slot)->y;
        if (ox >= Width || oy >= Height) return;

        for (int yy = 0; yy < Height; ++yy) {
            for (int xx = 0; xx < Width; ++xx) {
                int idx = yy * Width + xx;
                BYTE* cell = Inv + idx * 0x44;
                if (*(short*)cell == oldType && AsItem(cell)->x == ox && AsItem(cell)->y == oy) {
                    memset(cell, 0, 0x44);
                    *(short*)cell = (short)0xFFFF;
                }
            }
        }
    };

    clear_slot(Index);

    {
        int type = ConvertItemType(Item);
        if (type == 0xFF) return;
        if (Index < 0) return;
        int total = Width * Height + (isMainInventory ? 12 : 0);
        if (Index >= total) return;

        BYTE optByte = Item[1];
        BYTE durability = Item[2];
        BYTE byteHi = Item[3];
        BYTE extByte = Item[4];
        int level = (optByte >> 3) & 0x0F;

        AddItemToGrid(Inv, Width, Height, Index, type, level, optByte,
                      First ? 1 : 0, durability, byteHi, extByte);
        return;
    }
    // ─────────────────────────────────────────────────────────────────────────
    // CODIGO MUERTO: el bloque de arriba termina en `return` incondicional, asi
    // que nada de esto se ejecuta.  Se conserva por su documentacion de los
    // campos del slot, pero OJO antes de reactivarlo: el `Inv + Index * 0x44` de
    // abajo tiene el MISMO bug que se acaba de arreglar en `clear_slot` — para
    // `Index < 12` indexa la celda del grid en vez del wear slot de
    // CharacterMachine.
    // ─────────────────────────────────────────────────────────────────────────
    int type = ConvertItemType(Item);
    if (type == 0xFF) return;                     // empty / sentinel slot
    if (Index < 0) return;
    int total = Width * Height + 12;              // wear (12) + grid (W*H)
    if (Index >= total) return;

    // Grid stride: ITEM-raw is 0x44 (68) bytes per slot in 0.97k. Some tables
    // (e.g. char-list at LegacyInventory) use 0x44 too — same shape as inventory.
    BYTE* slot = Inv + Index * 0x44;

    // Copy item header + flags. 12 bytes is what 0.97k packets carry per slot
    // (type, level, dur, option, serial[8]).
    memcpy(slot, Item, 12);

    // Per-cell render-gate fields (per IDA sub_4E38B0 / RenderEquipment3D):
    //   slot+26 (Durability byte): high bit of Item[2]
    //   slot+27 (Option1 byte):    low bits of Item[3]
    //   slot+38 (Width grid coord, byte): rare item flag
    //   slot+62 (x grid pos), slot+63 (y grid pos)
    //   slot+56 (Key/dur-int gate, int): MUST be > 0 for the slot to render!
    //
    // Without slot+56 set, sub_4E38B0 line 60 `*(int *)&AsItem(slot)->Key > 0` fails →
    // the item is silently skipped from the render walk → invisible in grid.
    BYTE durability = Item[2];                    // raw durability byte
    if (durability == 0) durability = 1;          // ensure render gate
    *(int *)&AsItem(slot)->Key = (int)durability;

    // Set grid x/y from Index. For wear slots (Index < 12), use slot index 0
    // for x and 0 for y (wear slots are special-cased downstream). For grid
    // slots, decompose into (Index-12) → (x = idx % Width, y = idx / Width).
    if (Index >= 12) {
        int gridIdx = Index - 12;
        AsItem(slot)->x = (BYTE)(gridIdx % Width);
        AsItem(slot)->y = (BYTE)(gridIdx / Width);
    } else {
        AsItem(slot)->x = 0;
        AsItem(slot)->y = 0;
    }

    // IDA InsertInventoryItem L77-80 (LABEL_59).
    if (Inv == Inventory) SortInventory((short*)Inv);
    // (Anti-tamper hash-table ref-count for !First — skipped per policy.)
    (void)First;
}

// FUN_0046fe00 @ 0x0046FE00 — DeleteJoint(int Type, intptr_t Target, int SubType)

// Item_LegacyHelpers.cpp


extern void __cdecl operator_delete(void* ptr);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif

// IDA Hex-Rays intrinsic shims.
#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif


// ── New helpers needed by SecondPassword implementations ─────────────────────

// GetItemCount @ 0x00482FF0 — count of inventory items of given type+level
// IDA-ported: walks the 8×8 inventory grid (base InventoryGridBase..InventoryGridEnd,
// 17 ints per row, 136 ints per column) and counts matches.
// iType == -1: match any; iLevel == -1: match any.
int __cdecl GetItemCount(int siType, int iLevel) {
    int result = 0;
    int columns = 8;
    int *v3 = (int *)&InventoryGridEnd;
    do {
        int *v4 = v3;
        int v5 = 8;
        do {
            if ( ItemBehaviorType(*((short *)v4 - 28)) == siType   // 0.97.20: agregados por comportamiento
              && (siType == -1 || *v4 > 0)
              && (iLevel == -1 || ((*(v4 - 13) >> 3) & 0xF) == iLevel) )
            {
                ++result;
            }
            v4 -= 136;
            --v5;
        } while ( v5 );
        v3 -= 17;
    } while ( --columns > 0 );
    return result;
}

// GetItemSlot @ 0x00482D70 — get inventory slot index for given type+level
// IDA-ported: same 8×8 inventory grid walk as GetItemCount, returns first
// matching slot index (0..63) or -1. iLevel == -1 matches any level.
int __cdecl GetItemSlot(int siType, int iLevel) {
    int v2 = 7;
    int *v3 = (int *)&InventoryGridEnd;
LABEL_2: {
        int v4 = 7;
        int result = v2 + 56;
        int *v6 = v3;
        while ( ItemBehaviorType(*((short *)v6 - 28)) != siType || *v6 <= 0
                || (iLevel != -1 && ((*(v6 - 13) >> 3) & 0xF) != iLevel) )
        {
            --v4;
            v6 -= 136;
            result -= 8;
            if ( v4 < 0 )
            {
                v3 -= 17;
                --v2;
                if ( v2 >= 0 )
                    goto LABEL_2;
                return -1;
            }
        }
        return result;
    }
}

extern "C" DWORD GoldenArcherOpenType;   // Golden Archer panel flag (globals.cpp)
extern void __cdecl operator_delete(void* ptr);
extern void ClearActionObject(void);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif
#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif
#define ITEM_SPECIAL_SKILL_OPTION             0
#define ITEM_SPECIAL_LUCK_OPTION              1
#define ITEM_OPTION_ADD_PHYSI_DAMAGE_CODE     60
#define ITEM_OPTION_ADD_MAGIC_DAMAGE_CODE     61
#define ITEM_OPTION_ADD_DEFENSE_RATE_CODE     62
#define ITEM_OPTION_ADD_DEFENSE_CODE          63
#define ITEM_OPTION_ADD_EXCELLENT_DAMAGE_CODE 72
// IDA: CloseInventoryRelatedWindows (0x004CBA60)
// Cierra tienda / baul / chaos / trade / eventos y vacia sus pools.
//
// Unica implementacion de 0x4CBA60 (`CloseInventoryRelatedWindows` de
// UI_LegacyGameHelpers.cpp delega aca). La lista de flags es la del
// disassembly (0x4CBB46..0x4CBD2F):
//   ShopOpened, BKeyToggleGuard, RepairEnable_0 (DWORD en 0x07EAA134),
//   WarehouseOpened, StoragePinOkFlag, PinInputModeState, ChaosMixOpened, TradeOpened,
//   EventWindowOpened, g_bEventChipDialogEnable (0x07EAA128),
//   g_shEventChipCount (0x07EAA12C), g_bServerDivisionEnable/Accept.
//
// Pools (0x4CBD36..0x4CBD9C), Type = -1 y Key (+0x38) = 0:
//   120 registros de la tienda, 32 de la Chaos Machine, 32 de `Inventory` y
//   32 de OffsetTradeItems; y si TradeConfirmLatch == 1, tambien los 32 del trade
//   del otro jugador (TradeItemList / TradeItemKeyBase).
// Los DAT_ de esos bucles son alias de campo de los pools (globals.h).  El de
// 120 es el pool de 0x07EA5B30, que en el arbol es OffsetWarehouseItems; la
// tienda del port usa ademas su propio ShopItems (en IDA es el mismo pool),
// asi que se limpian los dos.
extern "C" BYTE OffsetWarehouseItems[];
extern "C" BYTE Inventory[];
extern "C" BYTE OffsetTradeItems[];
extern "C" BYTE OffsetMixItems[];
extern "C" BYTE ShopItems[];
extern "C" void Net_SendNpcTalkClose(void);
void __cdecl CloseInventoryRelatedWindows(void) {
    // DLL FixShopNpcClose (hook en 0x4CBB15): con la tienda abierta avisa al
    // server con el 0x31; el original no lo manda y MuEmu deja Interface.use
    // en 1, con lo que el siguiente NPC no responde.
    if (ShopOpened) Net_SendNpcTalkClose();
    ShopOpened              = 0;   // 0x07EAA118
    BKeyToggleGuard            = 0;   // 0x07EAA132
    RepairEnableFlag            = 0;   // RepairEnable_0
    WarehouseOpened         = 0;   // 0x07EAA119
    StoragePinOkFlag            = 0;   // 0x00559F5F
    PinInputModeState            = 0;   // 0x07EAA14C
    ChaosMixOpened          = 0;   // 0x07EAA11A
    TradeOpened             = 0;   // 0x07EAA11B
    EventWindowOpened       = 0;   // 0x07EAA11C
    GoldenArcherOpenType            = 0;   // g_bEventChipDialogEnable
    GoldenArcherItemCount            = 0;   // g_shEventChipCount
    g_bServerDivisionEnable = 0;   // 0x07EAA130
    g_bServerDivisionAccept = 0;   // 0x07EAA131

    auto clearItem = [](BYTE* rec) {
        *(short*)rec = (short)0xFFFF;
        *(DWORD*)(rec + 0x38) = 0;
    };
    for (int i = 0; i < 120; ++i) {                     // tienda
        clearItem(ShopItems + i * 0x44);
        clearItem(OffsetWarehouseItems + i * 0x44);     // pool de 0x07EA5B30
    }
    for (int i = 0; i < 32; ++i) {                      // Chaos Machine
        clearItem(OffsetMixItems + i * 0x44);
    }
    const bool yourTradeLatched = ((BYTE)TradeConfirmLatch == 1);   // 0x07EAA0E8
    for (int off = 0; off < 0x880; off += 0x44) {
        clearItem(OffsetTradeItems + off);
        clearItem(Inventory + off);
        if (yourTradeLatched) {
            *(unsigned short*)(TradeItemList + off) = 0xFFFF;
            *(DWORD*)(TradeItemKeyBase + off)          = 0;
        }
    }

    MoveDebounceCounter = 0;          // MouseUpdateTime
    PlayBuffer(25, 0, 0);
    PlayBuffer(28, 0, 0);
}

// FindTextA @ 0x004977F0 (32 lines) — MBCS-aware substring search
// Searches for needle in haystack. caseSensitive=true -> prefix match only.

// addr: 0x00482BE0  (sub_482BE0 / category -> inventory slot scan)
// ported from IDA raw/00482BE0_sub_482BE0.c
// 91-line item-type category lookup. Given a category (0,1,2 = right/left/crossbow
// equipped, 3 = force Type=454..452, 4 = force Type=451..448), derives the Type
// range [v2..v1] using QKeyItemType/64/68 (current equipped weapon per hand) and
// scans the 8x8 inventory grid (InventoryGridBase..InventoryGridEnd, 17 ints/row,
// 136 ints/col) for the first matching slot, returning a packed slot index.
// Returns -1 if Teleport flag is active and the range collapses to 458, or if no
// slot matches. NOTE: `Teleport` global is not declared in this translation unit
// — treated as 0 (never active); this keeps the fast path identical to IDA.
extern "C" BYTE OffsetInventoryItems[];
// IDA: sub_482BE0 (0x00482BE0)
int __cdecl Item_FindQuickSlotByCategory(int a1) {
    int v1;
    int v2;

    if (a1 < 3) {
        v1 = a1;
        v2 = a1;
    } else if (a1 == 3) {
        v1 = 454;
        v2 = 452;
    } else if (a1 == 4) {
        v1 = 451;
        v2 = 448;
    } else {
        v1 = a1;
        v2 = a1;
    }

    if (a1 == 0) {
        v1 = QKeyItemType;
        if (QKeyItemType == 456 || QKeyItemType == 457 || QKeyItemType == 468) {
            v2 = QKeyItemType;
        } else if (QKeyItemType >= 452 && QKeyItemType <= 454) {
            v1 = 454;
            v2 = 452;
        } else {
            v1 = 451;
            v2 = 448;
        }
    } else if (a1 == 1) {
        v1 = WKeyItemType;
        if (WKeyItemType == 456 || WKeyItemType == 457 || WKeyItemType == 468) {
            v2 = WKeyItemType;
        } else if (WKeyItemType < 448 || WKeyItemType > 451) {
            v1 = 454;
            v2 = 452;
        } else {
            v1 = 451;
            v2 = 448;
        }
    } else if (a1 == 2) {
        v1 = EKeyItemType;
        if (EKeyItemType == 456 || EKeyItemType == 457 || EKeyItemType == 468) {
            v2 = EKeyItemType;
        } else if (EKeyItemType >= 448 && EKeyItemType <= 451) {
            v1 = 451;
            v2 = 448;
        } else if (EKeyItemType >= 452 && EKeyItemType <= 454) {
            v1 = 454;
            v2 = 452;
        } else {
            v1 = 456;
            v2 = 456;
        }
    }

    // IDA sub_482BE0 L98: con el teleport en curso no se usa el Town Portal.
    if (Teleport && v1 == 458 && v2 == 458) {
        return -1;
    }
    if (v1 < v2) {
        return -1;
    }

    ITEM* inv = (ITEM*)OffsetInventoryItems;
    for (int wanted = v1; wanted >= v2; --wanted) {
        for (int slot = 0; slot < 64; ++slot) {
            ITEM* it = &inv[slot];
            if (it->Type == wanted && it->Durability > 0) {
                return slot;
            }
        }
    }
    return -1;
}

// ItemConvert @ 0x0047B910 — inventory/equipment item stat + option expansion.
// Ported directly from IDA structure/logic instead of the old minimal stub.
// IDA: ItemConvert (0x0047B910)
void __cdecl ItemConvert(ITEM* ip, int Attribute1, int Attribute2) {
    if (!ip) return;

    short wType = ip->Type;
    if (wType < 0) {
        ip->Part = (BYTE)-1;
        ip->SpecialNum = 0;
        memset(ip->Special, 0, sizeof(ip->Special));
        memset(ip->SpecialValue, 0, sizeof(ip->SpecialValue));
        return;
    }

    ITEM_ATTRIBUTE* table = (ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase;
    if (!table) return;

    ITEM_ATTRIBUTE* p = &table[wType];
    // 0.97.20: las reglas por rango de tipo (opciones, skill, excellent,
    // casillero) usan el vanilla que imita un agregado; los valores salen de
    // la fila del propio item (`p`).
    wType = (short)ItemBehaviorType(wType);
    int itemLevel = ((BYTE)Attribute1 >> 3) & 0xF;
    int itemExcel = ((BYTE)Attribute2) & 0x3F;
    int itemExt = (int)ip->byColorState;
    int excelAddValue = 0;
    bool bExtOption = ((itemExt % 4) == 1 || (itemExt % 4) == 2);

    // 97k: helper/potion inventory items must not inherit excellent state
    // from the ext-byte path. Letting them do so pushes RequireLevel +20 and
    // contaminates tooltip/render with equipment logic.
    if ((wType >= ITEM_HELPER_ANGEL && wType < 424) || wType >= ITEM_POTION_BASE) {
        bExtOption = false;
    }

    ip->Level = (BYTE)Attribute1;
    memset(ip->Special, 0, sizeof(ip->Special));
    memset(ip->SpecialValue, 0, sizeof(ip->SpecialValue));
    ip->SpecialNum = 0;
    ip->Color = 0;

    // itemExcel es FIEL a IDA ItemConvert (0x47B910), que hace exactamente esto
    // y nada mas (el DLL de inyeccion, Source/Client/Main/Item.cpp, tampoco agrega
    // nada):
    //     iItemExcel = Attribute2 & 63;
    //     if (Type 387..390 || 19 || 146 || 170) iItemExcel = 0;
    //
    // `bExtOption` NO alimenta la matematica de stats, pero si el
    // color del item (ip->Color / byColorState), que lo consumen
    // Render_PlayerEquipment y HUD_Pass4.  Ese bloque es otro injerto de origen
    // distinto y se audita aparte.
    if ((wType >= ITEM_WING_SPIRITS && wType <= ITEM_WING_DARKNESS) || wType == 19 || wType == 146 || wType == 170) {
        itemExcel = 0;
    }

    ip->TwoHand = p->TwoHand;
    ip->WeaponSpeed = p->AttackSpeed;
    ip->DamageMin = p->DamageMin;
    ip->DamageMax = p->DamageMax;
    ip->SuccessfulBlocking = p->DefenseRate;
    ip->Defense = p->Defense;
    ip->MagicDefense = p->MagicDefense;
    ip->WalkSpeed = p->WalkSpeed;

    switch (wType) {
    case 70:  excelAddValue = 15; break;
    case 134: excelAddValue = 30; break;
    case 167: excelAddValue = 25; break;
    default: break;
    }

    auto min9 = [](int v) -> int { return (v <= 9) ? v : 9; };
    auto post9_bonus = [](int lvl) -> int {
        int add = 0;
        for (int i = 0; i < lvl - 9; ++i) add += (i == 0) ? 4 : 5;
        return add;
    };
    auto push_special = [&](BYTE code, BYTE value = 0) {
        if (ip->SpecialNum < MAX_SPECIAL_OPTION) {
            ip->SpecialValue[ip->SpecialNum] = value;
            ip->Special[ip->SpecialNum] = code;
            ++ip->SpecialNum;
        }
    };

    if (p->DamageMin) {
        if (itemExcel > 0 && p->Level) {
            ip->DamageMin = (WORD)(ip->DamageMin + (excelAddValue ? excelAddValue : (25 * p->DamageMin / p->Level + 5)));
        }
        ip->DamageMin = (WORD)(ip->DamageMin + 3 * min9(itemLevel) + post9_bonus(itemLevel));
    }

    if (p->DamageMax) {
        if (itemExcel > 0 && p->Level) {
            ip->DamageMax = (WORD)(ip->DamageMax + (excelAddValue ? excelAddValue : (25 * p->DamageMin / p->Level + 5)));
        }
        ip->DamageMax = (WORD)(ip->DamageMax + 3 * min9(itemLevel) + post9_bonus(itemLevel));
    }

    if (p->DefenseRate) {
        if (itemExcel > 0 && p->Level) {
            ip->SuccessfulBlocking = (BYTE)(ip->SuccessfulBlocking + (25 * p->DefenseRate / p->Level + 5));
        }
        ip->SuccessfulBlocking = (BYTE)(ip->SuccessfulBlocking + 3 * min9(itemLevel) + post9_bonus(itemLevel));
    }

    if (p->Defense) {
        if (wType >= ITEM_SHIELD_BASE && wType < ITEM_HELM_BASE) {
            ip->Defense = (WORD)(ip->Defense + itemLevel);
        } else {
            if (itemExcel > 0 && p->Level) {
                ip->Defense = (WORD)(ip->Defense + (12 * p->Defense / p->Level + p->Level / 5 + 4));
            }
            ip->Defense = (WORD)(ip->Defense + ((wType >= ITEM_WING_SPIRITS && wType <= ITEM_WING_DARKNESS) ? 2 : 3) * min9(itemLevel) + post9_bonus(itemLevel));
        }
        // DESVIACION (CustomWing, catálogo 0.97.20): el ala custom suma
        // DefenseConstA por nivel en vez de la escala vanilla, como el server.
        if (const CatalogWing* wing = gContentCatalog.GetItemWing(ip->Type))
            ip->Defense = (WORD)(p->Defense + wing->DefenseConstA * itemLevel);
    }

    if (p->MagicDefense) {
        ip->MagicDefense = (WORD)(ip->MagicDefense + 3 * min9(itemLevel) + post9_bonus(itemLevel));
    }

    int levelAddValue = p->Level;
    if (itemExcel) levelAddValue += 25;

    if (p->RequireStrength) {
        unsigned int v = (unsigned int)(((unsigned long long)4123168605ULL * p->RequireStrength * (levelAddValue + 3 * itemLevel)) >> 32) >> 5;
        ip->RequireStrength = (WORD)(v + (v >> 31) + 20);
    } else {
        ip->RequireStrength = 0;
    }

    if (p->RequireAgility) {
        unsigned int v = (unsigned int)(((unsigned long long)4123168605ULL * p->RequireAgility * (levelAddValue + 3 * itemLevel)) >> 32) >> 5;
        ip->RequireDexterity = (WORD)(v + (v >> 31) + 20);
    } else {
        ip->RequireDexterity = 0;
    }

    if (wType == 395) {
        switch (itemLevel) {
        case 0: ip->RequireEnergy = 30; break;
        case 1: ip->RequireEnergy = 60; break;
        case 2: ip->RequireEnergy = 90; break;
        case 3: ip->RequireEnergy = 130; break;
        case 4: ip->RequireEnergy = 170; break;
        case 5: ip->RequireEnergy = 210; break;
        case 6: ip->RequireEnergy = 300; break;
        default: ip->RequireEnergy = (BYTE)Attribute2; break;
        }
    } else if (p->RequireEnergy) {
        ip->RequireEnergy = (WORD)(4 * p->RequireEnergy * (levelAddValue + 3 * itemLevel) / 100 + 20);
    } else {
        ip->RequireEnergy = 0;
    }

    int requireLevelAdd = 4;
    if (wType >= ITEM_WING_SPIRITS && wType <= ITEM_WING_DARKNESS) requireLevelAdd = 5;
    if (p->RequireLevel) {
        ip->RequireLevel = (WORD)(p->RequireLevel + itemLevel * requireLevelAdd);
    } else {
        ip->RequireLevel = 0;
    }

    if (wType == 426) {
        ip->RequireLevel = (WORD)(50 + ((((BYTE)Attribute1 >> 3) & 0xF) > 2 ? 0 : -30));
    }
    if (itemExcel > 0 && ip->RequireLevel) {
        ip->RequireLevel = (WORD)(ip->RequireLevel + 20);
    }

    if (wType >= ITEM_WING_SPIRITS && wType <= ITEM_WING_DARKNESS) {
        if (Attribute2 & 1)  push_special(80, (BYTE)(5 * (itemLevel + 10)));
        if (Attribute2 & 2)  push_special(81, (BYTE)(5 * (itemLevel + 10)));
        if (Attribute2 & 4)  push_special(82, 3);
        if (Attribute2 & 8)  push_special(83, 50);
        if (Attribute2 & 0x10) push_special(77, 5);
    }

    if (Attribute1 & 0x80) {
        const int catalogSkill = gContentCatalog.GetItemSkill(ip->Type);
        if (catalogSkill >= 0) {
            // The server owns weapon skills, including custom items. Zero
            // explicitly means no skill; only an absent entry uses vanilla rules.
            if (catalogSkill != 0)
                push_special((BYTE)catalogSkill, catalogSkill == 24 ? 6 : 0);
        } else {
            if (p->RequireClass[1]) {
                if (ip->Type >= 196 && ip->Type < ITEM_HELM_BASE) push_special(18);
                if (wType == 4 || wType == 7 || wType == 8) push_special(21);
                if (wType == 3 || wType == 6 || wType == 9 || wType == 11 || (wType >= 97 && wType <= 100)) push_special(20);
                if (wType == 5 || wType == 10 || wType == 13 || wType == 14 || wType == 16 || wType == 96 || (wType >= 103 && wType <= 105)) push_special(22);
                if (wType == 12 || (wType >= 34 && wType < ITEM_MACE_BASE) || wType == 65 || wType == 67 || wType == 68) push_special(19);
                if (wType == 15 || wType == 69 || wType == 70 || wType == 17) push_special(23);
                if (wType == 19 || wType == 106) push_special(22);
            }
            if (p->RequireClass[2]) {
                if (wType >= ITEM_BOW_BASE && wType < ITEM_STAFF_BASE && wType != 135 && wType != 143) push_special(24, 6);
            }
            if (p->RequireClass[3]) {
                if (wType == 18) push_special(23);
                else if (wType == 31) push_special(56);
            }
            if (wType == ITEM_HELPER_DINORANT) push_special(49);
        }
    }

    if (Attribute1 & 4) {
        if ((wType >= 0 && wType < ITEM_WING_ELF && wType != 135 && wType != 143) || (wType >= ITEM_WING_ELF && wType <= ITEM_WING_DARKNESS)) {
            push_special(64);
        }
    }

    int option3 = (Attribute1 & 3) + 4 * ((Attribute2 >> 6) & 1);
    if (option3) {
        if (wType == ITEM_HELPER_DINORANT) {
            if (option3 & 1) push_special(84, 5);
            if (option3 & 2) push_special(83, 50);
            if (option3 & 4) push_special(77, 5);
        } else {
            if (wType >= 0 && wType < ITEM_STAFF_BASE && wType != 135 && wType != 143) {
                push_special(60, (BYTE)(4 * option3));
                ip->RequireStrength = (WORD)(ip->RequireStrength + 5 * option3);
            }
            if (wType >= ITEM_STAFF_BASE && wType < ITEM_SHIELD_BASE) {
                push_special(61, (BYTE)(4 * option3));
                ip->RequireStrength = (WORD)(ip->RequireStrength + 5 * option3);
            }
            if (wType >= ITEM_SHIELD_BASE && wType < ITEM_HELM_BASE) {
                push_special(62, (BYTE)(5 * option3));
                ip->RequireStrength = (WORD)(ip->RequireStrength + 5 * option3);
            }
            if (wType >= ITEM_HELM_BASE && wType < ITEM_WING_ELF) {
                push_special(63, (BYTE)(4 * option3));
                ip->RequireStrength = (WORD)(ip->RequireStrength + 5 * option3);
            }
            if (wType >= 424 && wType < ITEM_POTION_BASE) {
                push_special(65, (BYTE)option3);
            }
            switch (wType) {
            case ITEM_WING_ELF: push_special(65, (BYTE)option3); break;
            case ITEM_WING_HEAVEN: push_special(61, (BYTE)(4 * option3)); break;
            case ITEM_WING_SATAN: push_special(60, (BYTE)(4 * option3)); break;
            case ITEM_WING_SPIRITS:
                if (itemExcel & 0x20) push_special(65, (BYTE)option3);
                else push_special(60, (BYTE)(4 * option3));
                break;
            case ITEM_WING_SOUL:
                if (itemExcel & 0x20) push_special(61, (BYTE)(4 * option3));
                else push_special(65, (BYTE)option3);
                break;
            case ITEM_WING_DRAGON:
                if (itemExcel & 0x20) push_special(60, (BYTE)(4 * option3));
                else push_special(65, (BYTE)option3);
                break;
            case ITEM_WING_DARKNESS:
                if (itemExcel & 0x20) push_special(60, (BYTE)(4 * option3));
                else push_special(61, (BYTE)(4 * option3));
                break;
            default: break;
            }
        }
    }

    if ((wType >= ITEM_SHIELD_BASE && wType < ITEM_WING_ELF) || (wType >= 424 && wType <= 425)) {
        if (Attribute2 & 0x20) push_special(66);
        if (Attribute2 & 0x10) push_special(67);
        if (Attribute2 & 8)    push_special(68);
        if (Attribute2 & 4)    push_special(69);
        if (Attribute2 & 2)    push_special(70);
        if (Attribute2 & 1)    push_special(71);
    }

    if ((wType >= 0 && wType < ITEM_SHIELD_BASE) || (wType >= 428 && wType <= 429)) {
        if (Attribute2 & 0x20) push_special(72);
        if ((wType >= ITEM_STAFF_BASE && wType < ITEM_SHIELD_BASE) || wType == 428) {
            if (Attribute2 & 0x10) push_special(75, (BYTE)(*(unsigned short*)((BYTE*)CharacterAttribute + 14) / 20));
            if (Attribute2 & 8)    push_special(76);
        } else {
            if (Attribute2 & 0x10) push_special(73, (BYTE)(*(unsigned short*)((BYTE*)CharacterAttribute + 14) / 20));
            if (Attribute2 & 8)    push_special(74);
        }
        if (Attribute2 & 4) push_special(77, 7);
        if (Attribute2 & 2) push_special(78);
        if (Attribute2 & 1) push_special(79);
    }

    const int partType = wType;
    // 0.97.20: un agregado sin comportamiento vanilla (un pet custom) usa la
    // columna Slot de Item.txt.
    if (partType >= ITEM_MAX_VANILLA) {
        const int slot = gContentCatalog.GetItemSlot(ip->Type);
        ip->Part = (slot >= 0) ? (BYTE)slot : (BYTE)-1;
        ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0);
        return;
    }
    if ((partType >= ITEM_BOW_BASE && partType < 136) || partType == 145) {
        ip->Part = 1;
        ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0);
        return;
    }
    if (partType >= 0) {
        if (partType < ITEM_SHIELD_BASE) { ip->Part = 0; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
        if (partType < ITEM_HELM_BASE) { ip->Part = 1; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
        if (partType < ITEM_ARMOR_BASE) { ip->Part = 2; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
        if (partType < ITEM_PANTS_BASE) { ip->Part = 3; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
        if (partType < ITEM_GLOVES_BASE) { ip->Part = 4; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
        if (partType < ITEM_BOOTS_BASE) { ip->Part = 5; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
        if (partType < ITEM_WING_ELF) { ip->Part = 6; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
        if (partType < 391) { ip->Part = 7; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
    }
    if (partType >= ITEM_HELPER_ANGEL && partType < 424) { ip->Part = 8; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
    if (partType >= 424 && partType < 428) { ip->Part = 10; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
    if (partType >= 428 && partType < ITEM_POTION_BASE) { ip->Part = 9; ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0); return; }
    ip->Part = (BYTE)-1;
    ip->Color = bExtOption ? 4 : (itemExcel > 0 ? 3 : 0);
}

// ItemValue delega en Item_CalculateValue (Item_Durability.cpp).
int __cdecl ItemValue(ITEM* ip, unsigned int goldType) {
    return Item_CalculateValue((void*)ip, (int)goldType);
}

// Item_Move.cpp


// SendRequestEquipmentItem @ 0x0043C250 — Equipment move / item drag
//
// El servidor exige Encrypt=1 para el opcode 0x24 (HackPacketCheck.txt:
// "36 * 1 0 0 0"); como C1 plano lo desconecta. Por eso va por
// `gNetwork.Send` (Game_SceneUpdate.cpp), el mismo helper que login
// (F1/01) y combat. Hace:
//   1. Chain XOR con s_LoginKey (i=3..len)
//   2. Stomp pkt[1] = LegacyPacketSerialSend++ (serial counter — server valida que sea
//      monotónico vía CSerialCheck::CheckSerial)
//   3. CSimpleModulus encrypt vía CSimpleModulus_Encode
//   4. C3 wrap: [C3][outerLen][encryptedBlob]
//   5. Send vía socket con WSAEWOULDBLOCK queue
//
// Layout plaintext esperado por gNetwork.Send: [C1][size][head][payload].
// Para 0x24 PMSG_ITEM_MOVE_RECV (ItemManager.h:39):
//   struct {
//     PBMSG_HEAD header;        // C1 : len=11 : 0x24
//     BYTE SourceFlag;          // 0=inventory, 1=trade, 2=warehouse, 3=chaos-box
//     BYTE SourceSlot;
//     BYTE ItemInfo[4];         // [type, optByte, dur, typeHi|exc]
//     BYTE TargetFlag;
//     BYTE TargetSlot;
//   };
// Total: 3 + 1 + 1 + 4 + 1 + 1 = 11 bytes.
//
// `pItem` (= pPickedItem = PickedItemData) es un buffer ITEM 0x44 bytes; los
// primeros 4 son el wire format del server (per Recv_Inventory):
//   pItem[0] = type byte 0
//   pItem[1] = optByte (level<<3 | skill | luck | options)
//   pItem[2] = durability
//   pItem[3] = type hi nibble | excellent
//
// `iSrcType` mapeo: 0=inventory, 1=trade, 2=warehouse, 3=equipment-direct-equip.
// `iDstIndex` codifica destino: para inventario es slot index puro (0..63);
// los callers ya pasan el slot encoded.
// C++-linkage forward decl matching Net.h:89.


int g_ItemMoveTargetDurBefore = -1;

void __cdecl SendRequestEquipmentItem(int srcFlag, int iSrcIndex, ITEM* pItem,
                                           int dstFlag, int iDstIndex) {
    if (!pItem) return;

    // [C1][size][0x24][srcF][srcS][item: 7 bytes][tgtF][tgtS].  0.97.20: el
    // item viaja en 7 bytes (PMSG_ITEM_MOVE_RECV del server con
    // MAX_ITEM_INFO = 7); antes eran 4 y el paquete medía 11.
    // gNetwork.Send pisa pkt[1] con el serial, aplica el chain-XOR y CSM y
    // emite el frame C3.
    BYTE pkt[16];
    memset(pkt, 0, sizeof(pkt));
    pkt[0]  = 0xC1;
    pkt[1]  = (BYTE)(7 + ITEM_INFO_SIZE);
    pkt[2]  = 0x24;
    pkt[3]  = (BYTE)srcFlag;
    pkt[4]  = (BYTE)iSrcIndex;
    ItemWire_FromItem((const BYTE*)pItem, pkt + 5);
    pkt[5 + ITEM_INFO_SIZE] = (BYTE)dstFlag;
    pkt[6 + ITEM_INFO_SIZE] = (BYTE)iDstIndex;

    // Para el merge de stacks: el server responde 0xFF y sólo manda la
    // durabilidad nueva del destino (0x2A), así que el sobrante del origen se
    // deduce comparando con la que tenía antes (Recv_Item.cpp NetRecv_24).
    g_ItemMoveTargetDurBefore = -1;
    if (srcFlag == 0 && dstFlag == 0 && iDstIndex >= 12 && iDstIndex < 76) {
        const ITEM* target = (const ITEM*)OffsetInventoryItems + (iDstIndex - 12);
        if (target->Type == pItem->Type) g_ItemMoveTargetDurBefore = target->Durability;
    }

    gNetwork.Send(pkt, 7 + ITEM_INFO_SIZE);

    // IDA: sub_4CDC70 y FUN_004D6470 — toda modificación de la oferta local
    // (inventario <-> Trade o Trade <-> Trade) bloquea la confirmación durante
    // 150 ticks cuando todavía no estaba confirmada. SecondPassword_ShowCheckBox descuenta
    // m_nMyTradeWait y RenderTrade tiñe la lámpara de rojo mientras dure.
    if ((srcFlag == 1 || dstFlag == 1) && m_bMyConfirm == 0) {
        TradeMyWait = 150;
    }
}

// Item_ServerValue.cpp
//
// Precios de items compatibles con el server MuEmu.
//
// El 0.97k calcula precio de compra/venta y costo de reparacion en el cliente
// (ItemValue 0x0047C690, ConvertRepairGold 0x004C3EF0), pero MuEmu usa otra
// formula (GameServer/Item.cpp, CItem::Value) y ademas manda dos tablas propias:
// F3/E3 (maximo de apilado) y F3/E4 (precios fijos de ItemValue.txt).  Con la
// formula del binario el tooltip muestra un precio y el server paga otro: los
// items con opciones se venden por mucho mas de lo que dice el cartel.
//
// El DLL de inyeccion lo arregla reemplazando las dos funciones
// (Source/Client/Main/Item.cpp: SetCompleteHook en 0x0047C690 y 0x004C3EF0) y
// recibiendo las dos tablas (Protocol.cpp, F3/E3 y F3/E4).  Esto es ese fix,
// portado.  Los ports de IDA quedan en Item_Durability.cpp como
// ItemValue_Vanilla / ConvertRepairGold_Vanilla.


int __cdecl ItemStack_GetMaxStack(int index, int level);


namespace pc_m15_1 {

using ItemStackInfo = Proto::ITEM_STACK;
using ItemValueInfo = Proto::ITEM_VALUE_INFO;

MU_VEC_TYPE(ItemStackInfo, ItemStackVec);
MU_VEC_TYPE(ItemValueInfo, ItemValueVec);
ItemStackVec s_ItemStack = MU_VEC_ZERO(ItemStackInfo);
ItemValueVec s_ItemValue = MU_VEC_ZERO(ItemValueInfo);

const unsigned long long kMaxItemPrice = 2000000000ULL;   // MAX_ITEM_PRICE

inline int ItemLevelOf(const ITEM* ip) { return (ip->Level >> 3) & 0xF; }

bool ValidEntry(const ItemStackInfo& entry)
{
    return entry.ItemIndex >= 0 && entry.ItemIndex < ITEM_MAX_EX &&
        entry.Level >= -1 && entry.Level <= 15 && entry.MaxStack >= 0 && entry.MaxStack <= 255;
}

bool ValidEntry(const ItemValueInfo& entry)
{
    // -1 conserva la fórmula por defecto; otros negativos no son precios.
    return entry.Index >= 0 && entry.Index < ITEM_MAX_EX && entry.Level >= -1 && entry.Level <= 15 &&
        entry.BuyValue >= -1 && entry.SellValue >= -1;
}

unsigned int DisplayPrice(unsigned long long value)
{
    return value > INT_MAX ? INT_MAX : (unsigned int)value;
}

// ItemStack.h / ItemValue.h del server: no publicar tablas truncadas o inválidas.
template <typename Header, typename T, typename Vec>
void ReadList(Vec& out, const BYTE* msg, int size)
{
    if (!msg || size < (int)sizeof(Header)) return;
    Header header;
    memcpy(&header, msg, sizeof(header));
    if (header.count > ((size_t)size - sizeof(Header)) / sizeof(T)) return;
    // Validar antes de reemplazar: un registro inválido conserva la tabla anterior.
    for (int n = 0; n < header.count; ++n) {
        T info;
        memcpy(&info, msg + sizeof(Header) + sizeof(T) * n, sizeof(info));
        if (!ValidEntry(info)) return;
    }
    out.resize(header.count);
    if (header.count) memcpy(out.data(), msg + sizeof(Header), header.count * sizeof(T));
}

// CItem::myCalcMaxDurability del DLL.
int CalcMaxDurability_MuEmu(const ITEM* ip, const ITEM_ATTRIBUTE* p, int level)
{
    if (ip->Type == 14 * 32 + 21) return 1;                          // Rena
    if (ip->Type == 13 * 32 + 18 || ip->Type == 14 * 32 + 19) return 1;  // Capa / Invitacion

    int dur = p->Durability;
    if (ip->Type >= 5 * 32 && ip->Type < 6 * 32) dur = p->MagicDurability;   // baculos

    if (level >= 5) {
        if (level == 10)      dur += level * 2 - 3;
        else if (level == 11) dur += level * 2 - 1;
        else                  dur += level * 2 - 4;
    } else {
        dur += level;
    }

    if (ip->Type != 19 && ip->Type != 4 * 32 + 18 && ip->Type != 5 * 32 + 10
        && ip->Part != 7 /* EQUIPMENT_WING */) {
        if ((ip->Option1 & 0x3F) != 0) dur += 15;
    }
    return dur > 255 ? 255 : dur;
}

bool FindValue(const ITEM* ip, bool sell, unsigned long long* value)
{
    const int level = ItemLevelOf(ip);
    for (const ItemValueInfo& it : s_ItemValue) {
        if (it.Index != ip->Type) continue;
        if (it.Level != -1 && it.Level != level) continue;
        const int v = sell ? it.SellValue : it.BuyValue;
        if (v < 0) continue;
        if (ItemStack_GetMaxStack(it.Index, level) == 0
            || it.Index == 4 * 32 + 7 || it.Index == 4 * 32 + 15) {
            *value = (unsigned long long)v;
        } else {
            *value = (unsigned long long)v * ip->Durability;
        }
        return true;
    }
    return false;
}

} // namespace
using namespace pc_m15_1;

void ItemServerValue_ResetSession()
{
    s_ItemStack.clear();
    s_ItemValue.clear();
}

// F3/E3: lista de apilado (DLL CItemStack::GCItemStackListRecv).
void Recv_ItemStackList(const BYTE* Msg, int Size)
{
    ReadList<Proto::PMSG_ITEM_STACK_LIST_SEND, ItemStackInfo, ItemStackVec>(s_ItemStack, Msg, Size);
}

// F3/E4: precios fijos (DLL CItemValue::GCItemValueListRecv).
void Recv_ItemValueList(const BYTE* Msg, int Size)
{
    ReadList<Proto::PMSG_ITEM_VALUE_LIST_SEND, ItemValueInfo, ItemValueVec>(s_ItemValue, Msg, Size);
}

int __cdecl ItemStack_GetMaxStack(int index, int level)
{
    for (const ItemStackInfo& it : s_ItemStack) {
        if (it.ItemIndex != index) continue;
        if (it.Level != -1 && it.Level != level) continue;
        return it.MaxStack;
    }
    return 0;
}

// CItem::ItemValue del DLL.  goldType 1 = precio de venta; cualquier otro valor
// devuelve el de compra (el 2 que pasa la reparacion incluido).
// IDA: ItemValue (0x0047C690); fórmula MuEmu y límites del resultado int.
int __cdecl ItemValue_MuEmu(void* item, int goldType)
{
    const ITEM* ip = (const ITEM*)item;
    if (!ip || ip->Type == -1 || ip->SpecialNum > MAX_SPECIAL_OPTION) return 0;
    const uintptr_t attrBase = ItemAttribute_Base();
    if (!attrBase || ip->Type < 0 || ip->Type >= ITEM_MAX_EX) return 0;
    const ITEM_ATTRIBUTE* info = (const ITEM_ATTRIBUTE*)(uintptr_t)(attrBase + ip->Type * sizeof(ITEM_ATTRIBUTE));
    // 0.97.20: igual que CItem::Value del server, los rangos van por el
    // comportamiento (GetKind), la sección por el índice real y el ala custom
    // por sus constantes.
    const int  kind       = ItemBehaviorType(ip->Type);
    const bool customWing = gContentCatalog.GetItemWing(ip->Type) != nullptr;

    const int  itemLevel = ItemLevelOf(ip);
    const bool skill     = ((ip->Level >> 7) & 1) != 0;
    const bool luck      = ((ip->Level >> 2) & 1) != 0;
    const int  addOption = (ip->Level & 3) + ((ip->Option1 & 64) >> 4);

    if (info->Money < 0) return 0;
    if (info->Money != 0) {
        unsigned int buy = info->Money;
        buy = buy >= 100 ? buy / 10 * 10 : buy;
        buy = buy >= 1000 ? buy / 100 * 100 : buy;
        unsigned int sell = info->Money / 3;
        sell = sell >= 100 ? sell / 10 * 10 : sell;
        sell = sell >= 1000 ? sell / 100 * 100 : sell;
        return (int)(goldType == 1 ? sell : buy);
    }

    unsigned long long price = 0;
    if (FindValue(ip, false, &price)) {
    } else if (info->Value > 0) {
        price = (unsigned long long)info->Value * info->Value * 10 / 12;
        if (kind >= 14 * 32 && kind <= 14 * 32 + 8) {
            if (kind == 14 * 32 + 3 || kind == 14 * 32 + 6) price *= 2;
            price *= 1ULL << itemLevel;
            price *= ip->Durability;
            if (price > kMaxItemPrice) price = kMaxItemPrice;
            unsigned int buy = DisplayPrice(price);
            buy = buy >= 10 ? buy / 10 * 10 : buy;
            unsigned int sell = (unsigned int)(price / 3);
            sell = sell >= 10 ? sell / 10 * 10 : sell;
            return (int)(goldType == 1 ? sell : buy);
        }
    } else {
        unsigned long long lvl = info->Level + itemLevel * 3;
        for (int n = 0; n < ip->SpecialNum; ++n) {
            if (ip->Special[n] != 0 && kind < 12 * 32) { lvl += 25; break; }
        }

        const int group = GetItemSection(ip->Type);
        if ((group == 12 && kind > 12 * 32 + 6 && !customWing) || group == 13 || group == 15) {
            price = lvl * lvl * lvl + 100;
            for (int n = 0; n < ip->SpecialNum; ++n) {
                if (ip->Special[n] == 65 /* ITEM_OPTION_ADD_HP_RECOVERY_RATE */) {
                    price += price * addOption;
                    break;
                }
            }
        } else {
            switch (itemLevel) {
            case 5:  lvl += 4;   break;
            case 6:  lvl += 10;  break;
            case 7:  lvl += 25;  break;
            case 8:  lvl += 45;  break;
            case 9:  lvl += 65;  break;
            case 10: lvl += 95;  break;
            case 11: lvl += 135; break;
            default: break;
            }

            if ((kind >= 12 * 32 && kind <= 12 * 32 + 6) || customWing)
                price = (lvl + 40) * lvl * lvl * 11 + 40000000;
            else
                price = (lvl + 40) * lvl * lvl / 8 + 100;

            if (kind >= 0 && kind < 6 * 32 && info->TwoHand == 0)
                price = price * 80 / 100;
            if (skill) price += price * 25 / 100;
            if (luck)  price += price * 25 / 100;
            if (addOption == 1) price += price * 60 / 100;
            if (addOption == 2) price += price * 140 / 100;
            if (addOption == 3) price += price * 280 / 100;
            if (addOption == 4) price += price * 560 / 100;
            for (int n = 0; n < 6; ++n) {
                if ((ip->Option1 & (1 << n)) != 0)
                    price += kind < 12 * 32 ? price * 100 / 100 : price * 25 / 100;
            }
        }
    }

    unsigned int buy = DisplayPrice(price);
    buy = buy >= 100 ? buy / 10 * 10 : buy;
    buy = buy >= 1000 ? buy / 100 * 100 : buy;

    const float baseDur = (float)CalcMaxDurability_MuEmu(ip, info, itemLevel);
    if (!FindValue(ip, true, &price)) price = price / 3;

    unsigned int sell = DisplayPrice(price);
    if (ip->Part <= 11 /* EQUIPMENT_WEAPON_RIGHT..EQUIPMENT_RING_LEFT */ && baseDur > 0.0f) {
        const float durability = ip->Durability > baseDur ? baseDur : (float)ip->Durability;
        sell = sell - (unsigned int)((sell * 0.6) * (1 - durability / baseDur));
    }
    sell = sell >= 100 ? sell / 10 * 10 : sell;
    sell = sell >= 1000 ? sell / 100 * 100 : sell;

    return (int)(goldType == 1 ? sell : buy);
}

// CItem::ConvertRepairGold del DLL.  Gold llega como precio de compra.
// IDA: ConvertRepairGold (0x004C3EF0).
unsigned int __cdecl ConvertRepairGold_MuEmu(int Gold, int Durability, int MaxDurability, short Type, char* Text)
{
    (void)Type;
    // DESVIACION: rechazar valores inválidos antes de sqrt y de convertir a unsigned.
    if (Gold < 0 || MaxDurability <= 0 || Durability < 0 || Durability > MaxDurability) {
        if (Text) strcpy(Text, "0");
        return 0;
    }
    const float dur     = (float)Durability;
    const float baseDur = (float)MaxDurability;

    long long repair = Gold / 3;
    if (repair > (long long)kMaxItemPrice) repair = kMaxItemPrice;
    repair = repair >= 100 ? repair / 10 * 10 : repair;
    repair = repair >= 1000 ? repair / 100 * 100 : repair;

    const float sq1 = (float)sqrt((float)repair);
    const float sq2 = (float)sqrt(sq1);
    float value = 3.0f * sq1 * sq2 * (1.0f - (baseDur > 0.0f ? dur / baseDur : 1.0f)) + 1.0f;
    if (dur <= 0) value *= 1.4f;

    int money = (int)(RepairEnable == 1 ? value * 2.5f : value);   // RepairEnable
    money = money >= 100 ? money / 10 * 10 : money;
    money = money >= 1000 ? money / 100 * 100 : money;

    if (Text) {
        if (money >= 1000000)
            sprintf(Text, "%d,%03d,%03d", money / 1000000, money / 1000 % 1000, money % 1000);
        else if (money >= 1000)
            sprintf(Text, "%d,%03d", money / 1000, money % 1000);
        else
            sprintf(Text, "%d", money);
    }
    return (unsigned int)money;
}

// Item_SpecialOption.cpp


// Item_GetDefenseWithSpecial @ 0x0047CFB0 (~17 lines) — get item special option value
// If item type==-1: return 0.
// IDA sub_47CFB0: defensa del item (Value[9]) + PlusSpecial(63) (opcion de
// defensa adicional).  El primer parametro no se usa.
extern "C" void __cdecl PlusSpecial(unsigned short *Value, int Special, const ITEM* Item);
unsigned int __cdecl Item_GetDefenseWithSpecial(DWORD ecx, short* param_1) {
    (void)ecx;
    if (!param_1 || *param_1 == -1) return 0;
    unsigned short value = (unsigned short)param_1[9];
    PlusSpecial(&value, 63, AsItem(param_1));
    return (unsigned int)(short)value;   // IDA devuelve short
}

extern void __cdecl operator_delete(void* ptr);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif

#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif

// ConvertItemType @ 0x0047B110 — ConvertItemType(BYTE* Item)  (21 bytes)
// Port FIEL desde IDA: returns Item[0] + 2*(Item[3] & 0x80). The high bit of
// Item[3] is the "Type Hi" flag used to distinguish item categories beyond
// 256 entries (e.g. shields >= 0x100).
//
// DESVIACION (0.97.20): el item viaja en 7 bytes y el nibble alto del byte 5
// lleva los bits 9-12 del índice (agregados >= 512).  Para un vanilla vale 0
// y el resultado es el del binario.
extern "C" int __cdecl ConvertItemType(BYTE* Item)
{
    return ItemWire_GetType(Item);
}

// ItemDrop_Render.cpp
// ItemDrop_Render @ 0x00473710  (214 lines, COMPLETO)
//
// Renderiza todos los items tirados en el suelo (drops). Soporta múltiples
// tipos visuales: cofres, espadas, cadenas/proyectiles, y misceláneos.
// Usa UV interpolados para animar los segmentos de cadena y proyectiles.
//
// ── POOL DE ITEMS ─────────────────────────────────────────────────────────────
//
//   Iterador base: ItemDropPoolBase (piVar5 = &ItemDropPoolBase)
//   Los campos son negativos al iterador → el struct real empieza antes.
//   La posición real del struct = piVar5 - 0x26e * 4 = piVar5 - 0x9B8
//   Stride: no determinado en las primeras 120 líneas (loop end at 0x7c602bc)
//
//   Campos del struct (relativo a piVar5):
//     piVar5[-0x26e] — char: active/visible flag
//     piVar5[-0x26d] — int: tipo visual del item
//       0x10a = cofre/caja     0x4e2 = especial
//       0x4e6 = espada A       0x4e7 = espada B (alias de 0x4e6 para tex)
//       0x4e5 = item genérico  0x4ec = cadena A
//       0x4ed = cadena B       0x4ee = misceláneo
//     piVar5[-0x26c] — int: sub-tipo (modifica textura y comportamiento)
//     piVar5[-0x261] — float: color R
//     piVar5[-0x260] — float: color G
//     piVar5[-0x25f] — float: color B
//     piVar5[-0x25a] — int: punto actual de la cadena (countdown)
//     piVar5[-0x259] — int: puntos totales de la cadena
//     *piVar5        — int: lifetime countdown (cap at 0x14 = 20)
//     piVar5[-0x25e] — posiciones de puntos (array, stride variable)
//
// ── SETUP GL POR TIPO ─────────────────────────────────────────────────────────
//
//   Items 0x4ec, 0x4ed, y 0x4e6 sub {7,10}: GL_SetBlendSrcAlpha() → GL_SetBlend2()
//   Todos los demás: GL_SetBlendAdditive() → Frame_UpdateTimer()
//
//   Type 0x10a (cofre/caja) — color faded por lifetime:
//     sub 0, 4: tex 0x4fd, glColor3f(lifetime/20 * R, ...)
//     sub 1:    tex 0x4e5, glColor3f(lifetime/20 * R, ...)
//     sub 2:    tex 0x4fe, glColor3f(lifetime/20 * R, ...)
//     sub 3:    tex 0x4e5, glColor3fv(full R,G,B)
//
//   Type 0x4e7 → tex 0x4e6 (alias); glColor3fv(R,G,B)
//   Todos los otros: GL_BindTextureSlot(type); glColor3fv(R,G,B)
//
// ── LOOP DE PUNTOS (para items multi-punto: cadenas, proyectiles) ─────────────
//
//   if piVar5[-0x25a] > 0:   // item tiene segmentos
//     pfVar4 = array de posiciones (stride: 3 floats × 2 = 6 floats por punto)
//
//     Para cada punto:
//       // UV interpolation (fade out desde punta hasta cola)
//       if tipo in {0x4ec, 0x4ed} o (0x4e6 sub {7,10}):
//         local_2c = (total - current) * 0.0625f    (UV lineal simple)
//         local_28 = (total - current - 1) * 0.0625f
//       else:
//         local_2c = (total - current) / (total_pts - 1)  (UV normalizado)
//         local_28 = (total - current - 1) / (total_pts - 1)
//
//       // Ángulo aleatorio por lifetime
//       local_24 = (ftol() % 1000) * 0.001f
//
//       // Ajuste de UV para 0x4e6/0x4e7 (espadas):
//       local_2c = (local_2c + local_2c) - local_24
//       local_28 = (local_28 + local_28) - local_24
//
//       // Tipo 0x4ec/0x4ed (cadenas): doble offset
//       local_24 += local_24; local_2c -= local_24; local_28 -= local_24
//
//       // Tipo 0x4ee (misceláneo) — draw explícito con glBegin:
//         fVar8 = (total_pts - current) / total_pts * 2 * R   (brightness fade)
//         glColor3f(fVar8, fVar8, fVar8)
//         glBegin(GL_QUADS = 7)
//         glTexCoord2f(local_2c, 0);   glVertex3fv(pfVar4 - 1)  (punto A)
//         glTexCoord2f(local_2c, 1.0); glVertex3fv(pfVar4 + 2)  (punto B)
//         // Para tipo 0x4ee (misceláneo) — quad completo:
//         glTexCoord2f(local_2c, 0);   glVertex3fv(pfVar4 - 1)  — punto anterior A
//         glTexCoord2f(local_2c, 1.0); glVertex3fv(pfVar4 + 2)  — punto anterior B
//         glTexCoord2f(local_28, 1.0); glVertex3fv(pfVar4 + 14) — punto actual B
//         glTexCoord2f(local_28, 0);   → glVertex3fv(pfVar4 + 11) — punto actual A
//         glEnd()
//
//       Para tipo 0x10a sub {0,4} (cofre) con punto especial:
//         if (local_20 == total/2) — punto central: dibujar sprite de destello
//           centroid = average(4 puntos)
//           CreateSprite(0x4fd, &centroid, alpha=0.2, &color, 0,0,0)
//             → DrawSprite(tex=0x4fd, pos, scale, color, …)
//
//       Para tipo 0x4e7 (espada B) — color fade basado en lifetime:
//         if ftol() == local_20: color = blue_fade_down
//         elif ftol() < local_20: color = 0.0
//         else: color = 0.7
//
//       Para otros (0x4e6, 0x4e5, 0x4ec, 0x4ed) — quad flipped:
//         if tipo != 0x4e5 sub 2:
//           glBegin(GL_QUADS)
//           glTexCoord2f(local_2c, 1.0); glVertex3fv(pfVar4 + 5)
//           glTexCoord2f(local_2c, 0);   glVertex3fv(pfVar4 + 8)
//           glTexCoord2f(local_28, 0);   glVertex3fv(pfVar4 + 20)
//           glTexCoord2f(local_28, 1.0); glVertex3fv(pfVar4 + 17)
//           glEnd()
//         Para 0x4e6/0x4e7: ajusta UV: local_2c += 2*local_24; local_28 += 2*local_24
//         glBegin(GL_QUADS)  — quad principal (igual que 0x4ee pero UV flipped)
//         glEnd()
//
//       local_20++; pfVar4 += 0xc  — siguiente punto (stride 12 floats = 3 pos × 4)
//
// ── STRIDE Y LÍMITE DEL POOL ────────────────────────────────────────────────
//
//   piVar5 avanza += 0x276 * 4 = 0x9D8 bytes por item
//   Límite: 0x7c5b4e8  → pool de ~12-16 items simultáneos
//   piVar5[-0x26e] = active (char): si '\0', salta item
//   piVar5[-0x26d] = tipo visual (int)
//   piVar5[-0x26c] = sub-tipo (int)
//   piVar5[-0x25a] = puntos actuales (int, countdown desde -0x259)
//   piVar5[-0x259] = puntos totales (int)
//   piVar5[-0x261,-0x260,-0x25f] = color R,G,B (float)
//   *piVar5 = lifetime countdown (cap 0x14=20)
//   pfVar4 = puntero a array de posiciones (stride 3 floats × 4 = 12 por punto)
//
// ── FUNCIÓN CROSS-REFERENCE ───────────────────────────────────────────────────
//
//   GL_SetBlendSrcAlpha  → GL_SetBlend2() — blend mode especial para cadenas/transparentes
//   GL_SetBlendAdditive  → Frame_UpdateTimer()
//   GL_BindTextureSlot  → Particle_SetTexture(type) — glBindTexture
//   0.0625f  → UV step constant
//   SinFreqWorldTimeBits  → lifetime-to-UV scale (0.001f aprox)
//   glBegin(7)    → GL_QUADS
//   glColor3f     → OpenGL color sin alpha
//   glColor3fv    → OpenGL color desde array
//   glTexCoord2f  → OpenGL UV coords
//   glVertex3fv   → OpenGL vertex position

// ItemDrop_Render2.cpp — RenderParticles @ 0x00478c00
// Sprite-pool render loop for decoration/item-drop billboards.
//
// Iterates a fixed sprite entity pool starting at (SpriteEntityPoolBase - 0x44) = 0x07abf5f0,
// stride 0x70 bytes, up to address limit 0x7b116b3 (~300 entries).
//
// Pool entry layout (relative to pool base, stride 0x70):
//   +0x00  char   active           — skip if 0
//   +0x04  uint   entity_type      — switch key; maps into type table at BitmapsWidth
//   +0x08  uint   anim_state       — animation sub-state (5/7/8 = special cases)
//   +0x0c  uint   scale_mult       — integer multiplier for world scale
//   +0x10  float  pos[3]           — world position (x, y, z)
//   +0x28  float  uv_base[3]       — UV base coords (used in 0x4df inner loop)
//   +0x38  int    tick / frame_src — frame source or tick counter
//   +0x40  uint   current_frame    — current sprite frame (may be updated by 0x4f4)
//   +0x44  uint   frame_counter    — incremented each call (first field named by Ghidra)
//   +0x48  float  scale_factor     — extra scale for 0x598 type
//   +0x58  float  anim_speed       — animation speed multiplier (for 0x4f4 type)
//   +0x68  float  base_frame       — base frame offset (for 0x4f4 type)
//
// Type table at BitmapsWidth, stride 0x38:
//   +0x00  float  scale_x          — base world-X scale per type
//   +0x04  float  scale_y          — base world-Y scale per type
//   +0x08  char   hide_flag        — if == 3: call GL_SetBlendAdditive() (hide anim sprite)
//
// Called from Scene_Login, Scene_CharSelect each frame to animate/draw background
// billboards (item drops, decorative glows, spell sprites).
//
// After per-type UV / frame computation, calls:
//   RenderSprite_0(type, pos, scale_x, scale_y, uv_base, frame, u0, v0, u_size, v_size)



// ─────────────────────────────────────────────────────────────────────────────


void RenderParticles(void)
{
    // DESVIACION (DLL Antilag, ret en 0x00478C00): sin efectos dinámicos.
    if (gUserSettings.GetAntilag(ANTILAG_DYNAMIC_EFFECTS)) return;
    // Itera el pool SpritePoolBase por índice, acotado a kParticlePoolSize slots.
    uint  *puVar8  = (uint*)((char*)SpritePoolBase + 0x44);  // +0x44 from slot 0 base
    uint   local_2c = 0;             // entry index / loop counter

    do {
        // active flag is at pool_base+0 = puVar8[-0x11]
        if ((char)puVar8[-0x11] == '\0') goto next_entry;

        {
            // DESVIACION: bounds-check de entity_type. La tabla en BitmapsWidth tiene
            // 0x600 entradas (stride 0x38); un tipo fuera de rango leería memoria inválida.
            uint entityType = puVar8[-0x10];
            if (entityType >= 0x600) goto next_entry;

            int   iVar2  = (int)entityType * TEXTURE_STRIDE;
            // El campo scale (slot+0x0c) es un FLOAT: reinterpretar los bits, no convertir
            // int→float. IDA: Width = Bitmaps[type].Width * *((float*)v1 - 14).
            float fVar13 = *(float *)((char *)&BitmapsWidth + iVar2) * *(float *)(puVar8 - 0xe);
            float fVar14 = *(float *)((char *)&BitmapsHeight + iVar2) * *(float *)(puVar8 - 0xe);

            // hide or show the character anim sprite based on type record flag
            if (((char *)&BitmapsBpp)[iVar2] == '\x03')
                GL_SetBlendAdditive();          // EnableAlphaBlend
            else
                // IDA 00478C00 L66-72:
                //     if (Bitmaps[v2].Components == 3) EnableAlphaBlend();
                //     else                             EnableAlphaTest(0);
                // `EnableAlphaTest` es **0x00511680** (= GL_SetBlendSrcOver). No confundir con
                // 0x511590 = `DisableTexture(bool)`, que hace glDisable(GL_TEXTURE_2D) y deja
                // las partículas pintadas con el color plano (blanco).
                GL_SetBlendSrcOver('\0');      // EnableAlphaTest(0)

            uint  uVar3  = puVar8[-0x10];  // entity_type (passed to RenderSprite_0)
            uint  uVar6;
            float fVar15, fVar16, fVar17, fVar18, fVar19;

            switch (uVar3)
            {
            // ── 0x4a6: simple 4-frame column strip ─────────────────────────
            case 0x4a6:
                uVar6 = *puVar8 & 0x80000003u;
                if ((int)uVar6 < 0) uVar6 = (uVar6 - 1u | 0xfffffffcu) + 1u;
                fVar19 = 1.0f; fVar18 = 0.25f; fVar17 = 0.0f;
                fVar16 = (float)(int)uVar6 * SpriteSheetColStep;
                fVar15 = *(float *)(puVar8 - 10);
                fVar13 = fVar13 * SpriteSheetColStep;
                break;

            // ── 0x4ab / 0x4ad: state-dependent column strip ────────────────
            case 0x4ab:
            case 0x4ad:
                uVar6 = puVar8[-0xf];
                if (uVar6 == 5 || uVar6 == 7 || uVar6 == 8) {
                    fVar15 = *(float *)(puVar8 - 1);
                } else {
                    fVar15 = *(float *)(puVar8 - 10);
                }
                uVar6 = *puVar8 & 0x80000003u;
                if ((int)uVar6 < 0) uVar6 = (uVar6 - 1u | 0xfffffffcu) + 1u;
                fVar19 = 1.0f; fVar18 = 0.25f; fVar17 = 0.0f;
                fVar16 = (float)(int)uVar6 * SpriteSheetColStep;
                fVar13 = fVar13 * SpriteSheetColStep;
                break;

            // ── 0x4b6: 2-row × 2-col grid strip ───────────────────────────
            case 0x4b6:
                fVar19 = 0.5f; fVar18 = 0.5f;
                uVar6 = *puVar8 & 0x80000001u;
                fVar17 = (float)((int)*puVar8 / 2) * HalfScale;
                if ((int)uVar6 < 0) uVar6 = (uVar6 - 1u | 0xfffffffeu) + 1u;
                fVar16 = (float)(int)uVar6 * HalfScale;
                fVar15 = 0.0f;
                break;

            // ── 0x4bf: 4-row × 4-col sprite sheet (row = tick/4) ──────────
            case 0x4bf:
            {
                uint uVar11;
                uVar6  = *puVar8;
                uVar11 = uVar6 & 0x80000003u;
                fVar17 = (float)((int)(uVar6 + ((int)uVar6 >> 0x1f & 3u)) >> 2) * SpriteSheetColStep
                         + 0.005f;
                if ((int)uVar11 < 0) uVar11 = (uVar11 - 1u | 0xfffffffcu) + 1u;
                fVar15 = (float)(int)uVar11;
                // shared tail with 0x596
                fVar19 = 0.24f; fVar18 = 0.24f;
                fVar16 = fVar15 * SpriteSheetColStep + 0.005f;
                fVar15 = 0.0f;
                break;
            }

            // ── 0x4c0: same as 0x4a6 (fall-through to shared code) ────────
            case 0x4c0:
                uVar6 = *puVar8 & 0x80000003u;
                if ((int)uVar6 < 0) uVar6 = (uVar6 - 1u | 0xfffffffcu) + 1u;
                fVar19 = 1.0f; fVar18 = 0.25f; fVar17 = 0.0f;
                fVar16 = (float)(int)uVar6 * SpriteSheetColStep;
                fVar15 = *(float *)(puVar8 - 10);
                fVar13 = fVar13 * SpriteSheetColStep;
                break;

            // ── 0x4c4: show anim on states 2/5, single-frame otherwise ────
            case 0x4c4:
                if (puVar8[-0xf] == 2 || puVar8[-0xf] == 5)
                    GL_SetBlendSrcAlpha();
                fVar19 = 1.0f; fVar18 = 1.0f; fVar17 = 0.0f; fVar16 = 0.0f;
                fVar15 = (puVar8[-0xf] == 6) ? 0.0f : *(float *)(puVar8 - 1);
                uVar3  = puVar8[-0x10];
                break;

            // ── 0x4d9: 3×3 sprite-sheet (row = tick%9/3, col = tick%9%3) ──
            case 0x4d9:
                fVar17 = (float)(((int)*puVar8 % 9) / 3) * SpriteSheetColStep + 0.005f;
                fVar15 = (float)(((int)*puVar8 % 9) % 3);
                // shared tail with 0x596
                fVar19 = 0.24f; fVar18 = 0.24f;
                fVar16 = fVar15 * SpriteSheetColStep + 0.005f;
                fVar15 = 0.0f;
                break;

            // ── 0x4df: multi-frame interpolated trail (special inner loop) ─
            case 0x4df:
            {
                // Renders up to (local_3c+1) blended frames along a trail
                // using positions interpolated from puVar8[2..4] and tick math.
                int   local_3c = (int)(local_2c & 0x80000007u);
                if (local_3c < 0) local_3c = (local_3c - 1 | -8) + 1;
                local_3c += 0x16;

                int iVar9 = ((int)(puVar8[-3] + ((int)puVar8[-3] >> 0x1f & 3)) >> 2)
                            + (int)puVar8[-0xf];
                int iVar2b  = iVar9 / 10;
                iVar9       = iVar9 % 10;

                if (0 <= local_3c) {
                    int local_38 = 0;
                    float local_18[6];
                    do {
                        float *pfVar7 = (float *)(puVar8 + 2);
                        for (int iVar10 = 0; iVar10 < 3 * 4; iVar10 += 4) {
                            int iVar4 = iVar2b + 1;
                            int iVar5 = iVar4 % 3;
                            int iVar1 = (iVar4 - 1) % 3;
                            // interpolated world position
                            local_18[iVar10/4 + 3] =
                                pfVar7[-0xf] - (float)local_3c * pfVar7[0] * 0.1f;

                            int local_30 = (local_38 > 9) ? 10 : local_38;
                            uint local_34 = puVar8[-3];
                            if ((int)local_34 > 9) local_34 = 10;

                            local_18[iVar10/4] =
                                (float)(int)local_34 * SinFreqWorldTime *
                                ((float)iVar9 * *(float *)(puVar8 + iVar5 - 7) +
                                 (float)(10 - iVar9) * *(float *)(puVar8 + iVar1 - 7))
                                * (float)local_30;
                            pfVar7++;
                            iVar2b++;
                        }
                        RenderSprite_0(0x4df, local_18 + 3, fVar13, fVar14,
                                     local_18, *(float *)(puVar8 - 1),
                                     0.0f, 0.0f, 1.0f, 1.0f);
                        local_3c--;
                        local_38++;
                    } while (0 <= local_3c);
                }
                goto next_entry;   // already drew above; skip final RenderSprite_0 call
            }

            // ── 0x4e1: single-frame or skip based on anim_state ───────────
            case 0x4e1:
                if (puVar8[-0xf] == 4) {
                    // fall through to default-style draw with current_frame
                    fVar15 = *(float *)(puVar8 - 1);
                    fVar19 = 1.0f; fVar18 = 1.0f; fVar17 = 0.0f; fVar16 = 0.0f;
                    break;
                }
                if (puVar8[-3] != 0x3c) {
                    // default: single frame
                    fVar15 = *(float *)(puVar8 - 1);
                    fVar19 = 1.0f; fVar18 = 1.0f; fVar17 = 0.0f; fVar16 = 0.0f;
                    break;
                }
                goto next_entry;

            // ── 0x4f4: time-driven animated frame (updates current_frame) ──
            case 0x4f4:
                if (puVar8[-0xf] == 0 || puVar8[-0xf] == 3) {
                    // pick speed constant based on even/odd entry index
                    uint uVar6b = local_2c & 0x80000001u;
                    bool bEven;
                    if ((int)uVar6b < 0) bEven = (uVar6b - 1u | 0xfffffffeu) == 0xffffffffu;
                    else                 bEven = (uVar6b == 0);
                    float fSpeed = bEven ? AnimSpeedB : AnimSpeedA;
                    // update current_frame = delta * entry_speed * speed + base_frame
                    // (float field: escribir bits float, no truncar a int)
                    *(float *)(puVar8 - 1) = WorldTime * *(float *)(puVar8 + 5) * fSpeed
                                        + *(float *)(puVar8 + 9);
                }
                fVar15 = *(float *)(puVar8 - 1);
                fVar19 = 1.0f; fVar18 = 1.0f; fVar17 = 0.0f; fVar16 = 0.0f;
                break;

            // ── 0x596: 4-row × 4-col sheet (same formula as 0x4bf) ─────────
            case 0x596:
            {
                uint uVar11;
                uVar6  = *puVar8;
                uVar11 = uVar6 & 0x80000003u;
                fVar17 = (float)((int)(uVar6 + ((int)uVar6 >> 0x1f & 3u)) >> 2) * SpriteSheetColStep
                         + 0.005f;
                if ((int)uVar11 < 0) uVar11 = (uVar11 - 1u | 0xfffffffcu) + 1u;
                fVar15 = (float)(int)uVar11;
                fVar19 = 0.24f; fVar18 = 0.24f;
                fVar16 = fVar15 * SpriteSheetColStep + 0.005f;
                fVar15 = 0.0f;
                break;
            }

            // ── 0x598: scaled billboard with per-entry size factor ─────────
            case 0x598:
                fVar15 = *(float *)(puVar8 - 1);
                fVar19 = 0.99f; fVar18 = 0.99f;
                fVar17 = 0.11f; fVar16 = 0.11f;
                fVar14 = fVar14 * 0.3f;
                fVar13 = fVar13 * *(float *)(puVar8 + 1);
                break;

            // ── default: plain single-frame quad ──────────────────────────
            default:
                fVar15 = *(float *)(puVar8 - 1);
                fVar19 = 1.0f; fVar18 = 1.0f; fVar17 = 0.0f; fVar16 = 0.0f;
                break;
            } // switch

            RenderSprite_0(uVar3,
                         (float *)(puVar8 - 0xd),  // world pos
                         fVar13, fVar14,
                         (float *)(puVar8 - 7),     // uv_base
                         fVar15, fVar16, fVar17, fVar18, fVar19);
        }

    next_entry:
        puVar8   += 0x1c;   // advance by 0x70 bytes (0x1c * sizeof(uint))
        local_2c += 1;
    } while (local_2c < (uint)kParticlePoolSize);
}
