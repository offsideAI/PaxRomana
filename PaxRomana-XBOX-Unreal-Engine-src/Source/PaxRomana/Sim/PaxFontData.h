// Ported from Game/FontData.g.cs of the C# edition: the baked fonts (Cinzel and Barlow Condensed, SIL Open Font
// License), as base64 text of one gzip stream. The data itself is in PaxFontData.g.cpp, which is generated.
#pragma once

namespace pax
{
    namespace FontData
    {
        extern const char* const Chunks[];      // concatenate them in order to get the base64 text
        extern const int ChunkCount;
    }
}
