// Copyright 2026 Maciekbac (https://github.com/Maciekbac).
// SPDX-License-Identifier: Apache-2.0
// Adapted from temp433 gen_assets.py at 222554c for the Waveshare receiver.
// Quansheng UI/radio assets are omitted. Timing is expressed in 50 us ticks.
// The field pairs encode position and width, with bit order in the high nibble.
// See docs/licenses/temp433-NOTICE.txt and docs/licenses/temp433-Apache-2.0.txt.

constexpr Fixture Fixtures[] = {
    {Protocol::Rubicson, 0, 36, "2CA0D7FA40", 1, 44, 3, 215, -1, 1},
    {Protocol::Nexus, 0, 36, "2DEFE9F360", 2, 45, 3, -23, 54, 1},
    {Protocol::AuriolAhfl, 1, 42, "2EA0D76C4100", 1, 46, 3, 215, 54, 1},
    {Protocol::Esperanza, 1, 42, "0BF94D98F800", 2, 47, 3, 205, 54, 0},
    {Protocol::InFactory, 1, 40, "308F635542", 2, 48, 2, 205, 54, 0},
    {Protocol::Vauno, 1, 42, "31AFE96CD4C0", 2, 49, 3, -23, 54, 0},
    {Protocol::Tx960, 1, 32, "32E0D77B", 2, 50, 3, 215, -1, 1},
    {Protocol::BresserSt1005h, 1, 38, "19F7F4B630", 2, 51, 3, -23, 54, 0},
    {Protocol::GtWt02, 1, 37, "34A0D76DB8", 1, 52, 3, 215, 54, 0},
    {Protocol::GtWt02, 1, 39, "CD7BFA5B1C", 1, 53, 3, -23, 54, 0},
    {Protocol::AlectoV1, 1, 36, "68DEB02A00", 2, 22, 2, 215, 54, 0},
    {Protocol::TfaTwin, 1, 36, "E8E97F4B20", 2, 23, 2, -23, 54, 0},
    {Protocol::Prologue, 1, 36, "538A0D7360", 2, 56, 3, 215, 54, 1},
    {Protocol::AuriolAfw2, 2, 36, "39AFE9A360", 2, 57, 3, -23, 54, 1},
    {Protocol::Tx141Th, 3, 40, "3AA2D13686", 1, 58, 2, 221, 54, 0},
    {Protocol::Bresser3ch, 4, 40, "3BE635368C", 1, 59, 2, 205, 54, 0},
    {Protocol::AuriolHg02832, 5, 40, "3C36E0D7A4", 1, 60, 3, 215, 54, 0},
    {Protocol::GtWt03, 5, 41, "3D36EFE9D780", 2, 61, 3, -23, 54, 0},
    {Protocol::Emos, 6, 120, "2AA5C13E65B7824320D7362B040BA1", 1, 62, 3, 215, 54, 1},
    {Protocol::LaCrosseTx, 7, 44, "0A07F7195390", 1, 63, 0, 219, -1, -1},
};
