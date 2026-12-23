#pragma once
#include <cstddef>
#include <cstdint>
#include <type_traits>

// Registro runtime ITEM: mismo contrato de 68 bytes en x86 y x64.
// No es el registro de item.bmd ni un paquete de red.
constexpr size_t kItemSpecialOptionCount = 9;

struct ITEM  // size = 68
{
    /*+00*/ short  Type;
    /*+04*/ int    Level;
    /*+08*/ unsigned char   Part;
    /*+09*/ unsigned char   Class;
    /*+10*/ unsigned char   TwoHand;
    /*+12*/ unsigned short   DamageMin;
    /*+14*/ unsigned short   DamageMax;
    /*+16*/ unsigned char   SuccessfulBlocking;
    /*+18*/ unsigned short   Defense;
    /*+20*/ unsigned short   MagicDefense;
    /*+22*/ unsigned char   WeaponSpeed;
    /*+24*/ unsigned short   WalkSpeed;
    /*+26*/ unsigned char   Durability;
    /*+27*/ unsigned char   Option1;
    /*+28*/ unsigned short   RequireStrength;
    /*+30*/ unsigned short   RequireDexterity;
    /*+32*/ unsigned short   RequireEnergy;
    /*+34*/ unsigned short   RequireLevel;
    /*+36*/ unsigned char   SpecialNum;
    /*+37*/ unsigned char   Special[kItemSpecialOptionCount];
    /*+46*/ unsigned char   SpecialValue[kItemSpecialOptionCount];
    /*+56*/ unsigned int  Key;
    /*+60*/ unsigned char   Unknown;
    /*+61*/ unsigned char   byColorState;
    /*+62*/ unsigned char   x;
    /*+63*/ unsigned char   y;
    /*+64*/ unsigned char   Color;
};
static_assert(sizeof(ITEM) == 68, "ITEM");
static_assert(offsetof(ITEM, Type) == 0, "ITEM::Type");
static_assert(offsetof(ITEM, Level) == 4, "ITEM::Level");
static_assert(offsetof(ITEM, Part) == 8, "ITEM::Part");
static_assert(offsetof(ITEM, Class) == 9, "ITEM::Class");
static_assert(offsetof(ITEM, TwoHand) == 10, "ITEM::TwoHand");
static_assert(offsetof(ITEM, DamageMin) == 12, "ITEM::DamageMin");
static_assert(offsetof(ITEM, DamageMax) == 14, "ITEM::DamageMax");
static_assert(offsetof(ITEM, SuccessfulBlocking) == 16, "ITEM::SuccessfulBlocking");
static_assert(offsetof(ITEM, Defense) == 18, "ITEM::Defense");
static_assert(offsetof(ITEM, MagicDefense) == 20, "ITEM::MagicDefense");
static_assert(offsetof(ITEM, WeaponSpeed) == 22, "ITEM::WeaponSpeed");
static_assert(offsetof(ITEM, WalkSpeed) == 24, "ITEM::WalkSpeed");
static_assert(offsetof(ITEM, Durability) == 26, "ITEM::Durability");
static_assert(offsetof(ITEM, Option1) == 27, "ITEM::Option1");
static_assert(offsetof(ITEM, RequireStrength) == 28, "ITEM::RequireStrength");
static_assert(offsetof(ITEM, RequireDexterity) == 30, "ITEM::RequireDexterity");
static_assert(offsetof(ITEM, RequireEnergy) == 32, "ITEM::RequireEnergy");
static_assert(offsetof(ITEM, RequireLevel) == 34, "ITEM::RequireLevel");
static_assert(offsetof(ITEM, SpecialNum) == 36, "ITEM::SpecialNum");
static_assert(offsetof(ITEM, Special) == 37, "ITEM::Special");
static_assert(offsetof(ITEM, SpecialValue) == 46, "ITEM::SpecialValue");
static_assert(offsetof(ITEM, Key) == 56, "ITEM::Key");
static_assert(offsetof(ITEM, Unknown) == 60, "ITEM::Unknown");
static_assert(offsetof(ITEM, byColorState) == 61, "ITEM::byColorState");
static_assert(offsetof(ITEM, x) == 62, "ITEM::x");
static_assert(offsetof(ITEM, y) == 63, "ITEM::y");
static_assert(offsetof(ITEM, Color) == 64, "ITEM::Color");
static_assert(alignof(ITEM) == 4, "Alineacion de ITEM");
static_assert(std::is_standard_layout<ITEM>::value, "Layout estandar de ITEM");
static_assert(std::is_trivially_copyable<ITEM>::value, "ITEM copiable por bytes");
