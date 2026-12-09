/*
    ==============================================================================

        ViewGeometry.h
        Author: Noah Baxter

        Per-highway view geometry choices. Each highway carries its own copy,
        filled by the editor from its instance's state, so a view setting in
        one plugin instance never reaches another.

    ==============================================================================
*/

#pragma once

struct ViewGeometry
{
    static constexpr float DEFAULT_BEMANI_HWY_SCALE = 1.0f;

    bool bemani = false;
    // Highway length in flat mode: position units spread over the strike-to-top span.
    float bemaniHwyScale = DEFAULT_BEMANI_HWY_SCALE;

    bool operator==(const ViewGeometry& o) const
    {
        return bemani == o.bemani && bemaniHwyScale == o.bemaniHwyScale;
    }
    bool operator!=(const ViewGeometry& o) const { return !(*this == o); }
};
