/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of RFX Firmware.
 *
 * Copyright (C) 2026 Rotorflight Project.
 *
 * RFX Firmware is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * RFX Firmware is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <https://www.gnu.org/licenses/>.
 */

/// Build identity: the board name, the part fitted and the firmware version
/// reach the image intact rather than arriving empty or from the wrong define.
/// Declared in core/modules/version/version.h.

#include "core/modules/version/version.h"

#include <cstring>

#include <CppUTest/TestHarness.h>

TEST_GROUP(Version){};

TEST(Version, TargetNameIsPresent)
{
    CHECK_COMPARE(std::strlen(TargetName), >, 0u);
}

TEST(Version, McuNameIsPresent)
{
    CHECK_COMPARE(std::strlen(McuName), >, 0u);
}

/// A version that never reached the build defines arrives as 0.0.0.
TEST(Version, VersionNumbersArePresent)
{
    CHECK_COMPARE(VersionMajor + VersionMinor + VersionPatch, >, 0u);
}

TEST(Version, MatchesTheBuildDefines)
{
    UNSIGNED_LONGS_EQUAL(RFX_VERSION_MAJOR, VersionMajor);
    UNSIGNED_LONGS_EQUAL(RFX_VERSION_MINOR, VersionMinor);
    UNSIGNED_LONGS_EQUAL(RFX_VERSION_PATCH, VersionPatch);
}
