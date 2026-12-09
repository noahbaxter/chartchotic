#include "ChartExporter.h"
#include "ChartExportRules.h"
#include "../Utils/SupportPaths.h"

namespace
{
    /**
        The audio names the games look for, which is also what we write.

        The order is the order a game resolves them in, so a folder holding
        both song.opus and song.mp3 plays the opus and ignores the mp3. That
        is why a format change has to clear the old one rather than just write
        the new one beside it.
    */
    const char* const kAudioFileNames[] = { "song.opus", "song.ogg", "song.mp3", "song.wav", nullptr };

    // Well past any install's sink count; enumeration normally stops on its own first.
    constexpr int kMaxSinkProbe = 64;

    // A region read back can differ from the bounds it was made with by float noise.
    constexpr double kRegionMatchToleranceSec = 0.001;
}

ChartExporter::ChartExporter(ReaperMidiProvider& p)
    : provider(p), apis(p.getAPIs()), getReaperApi(p.getReaperGetFunc())
{
}

ChartMidiWriter::Result ChartExporter::writeNotesMidi(const TimeRange& range,
                                                      const juce::File& folder,
                                                      const juce::String& songName)
{
    ChartMidiWriter writer(provider);
    return writer.write(range.startSec, range.endSec, folder, songName);
}

juce::File ChartExporter::logFile()
{
    return chartchoticLogDir().getChildFile("export.log");
}

void ChartExporter::log(const juce::String& message)
{
    auto file = logFile();
    file.getParentDirectory().createDirectory();

    juce::String stamped;
    for (const auto& line : juce::StringArray::fromLines(message.trimEnd()))
        stamped << juce::Time::getCurrentTime().toString(false, true, true, true)
                << "  " << line << "\n";

    file.appendText(stamped, false, false, "\n");
}

void ChartExporter::logContext() const
{
    log("=== export requested ===\n" + describeContext());
}

void* ChartExporter::project() const
{
    return ReaperApiHelpers::getProject(getReaperApi);
}

bool ChartExporter::available() const
{
    return getReaperApi != nullptr
        && apis.PCM_Sink_Enum != nullptr
        && apis.GetSetProjectInfo_String != nullptr
        && apis.GetSet_LoopTimeRange2 != nullptr;
}

juce::String ChartExporter::Sink::readableFourcc() const
{
    char code[5] = {};
    code[0] = (char)((fourcc >> 24) & 0xFF);
    code[1] = (char)((fourcc >> 16) & 0xFF);
    code[2] = (char)((fourcc >> 8) & 0xFF);
    code[3] = (char)(fourcc & 0xFF);
    return juce::String(juce::CharPointer_UTF8(code));
}

juce::String ChartExporter::Sink::formatCode() const
{
    // PCM_Sink_Enum hands back the fourcc the way it reads ("wave", "mp3l"),
    // but RENDER_FORMAT wants it byte-reversed. Confirmed twice: project files
    // store the WAV sink as "evaw", and the SDK's own MP3 example is "l3pm".
    char code[5] = {};
    code[0] = (char)(fourcc & 0xFF);
    code[1] = (char)((fourcc >> 8) & 0xFF);
    code[2] = (char)((fourcc >> 16) & 0xFF);
    code[3] = (char)((fourcc >> 24) & 0xFF);
    return juce::String(juce::CharPointer_UTF8(code));
}

std::vector<ChartExporter::Sink> ChartExporter::availableSinks() const
{
    std::vector<Sink> sinks;
    if (!apis.PCM_Sink_Enum) return sinks;

    // Enumeration ends when the callback stops handing back a description.
    for (int i = 0; i < kMaxSinkProbe; ++i)
    {
        const char* desc = nullptr;
        unsigned int fourcc = apis.PCM_Sink_Enum(i, &desc);
        if (fourcc == 0 && desc == nullptr) break;
        sinks.push_back({ fourcc, desc ? juce::String(desc) : juce::String() });
    }
    return sinks;
}

std::vector<ChartExporter::Sink> ChartExporter::compressedSinks() const
{
    std::vector<Sink> out;
    for (const auto& s : availableSinks())
    {
        auto d = s.description.toLowerCase();
        if (d.contains("opus") || d.contains("ogg") || d.contains("vorbis") || d.contains("mp3"))
            out.push_back(s);
    }
    return out;
}

ChartExporter::TimeRange ChartExporter::timeSelection() const
{
    TimeRange range;
    void* proj = project();
    if (!proj || !apis.GetSet_LoopTimeRange2) return range;

    double start = 0.0, end = 0.0;
    apis.GetSet_LoopTimeRange2(proj, false, false, &start, &end, false);
    range.startSec = start;
    range.endSec = end;
    return range;
}

void ChartExporter::setTimeSelection(const TimeRange& range) const
{
    void* proj = project();
    if (!proj || !apis.GetSet_LoopTimeRange2 || !range.exists()) return;

    double start = range.startSec, end = range.endSec;
    apis.GetSet_LoopTimeRange2(proj, true, false, &start, &end, false);
}

std::vector<ChartExporter::Region> ChartExporter::regions() const
{
    std::vector<Region> out;
    void* proj = project();
    if (!proj || !apis.CountProjectMarkers || !apis.EnumProjectMarkers3) return out;

    int markers = 0, regionCount = 0;
    int total = apis.CountProjectMarkers(proj, &markers, &regionCount);
    for (int i = 0; i < total; ++i)
    {
        bool isRegion = false;
        double pos = 0.0, rgnEnd = 0.0;
        const char* name = nullptr;
        int number = 0, colour = 0;
        if (!apis.EnumProjectMarkers3(proj, i, &isRegion, &pos, &rgnEnd, &name, &number, &colour))
            continue;
        if (!isRegion) continue;

        Region region;
        region.name = name ? juce::String(name) : juce::String();
        region.startSec = pos;
        region.endSec = rgnEnd;
        region.index = number;

        // The GUID lives on the marker, so look it up first. Null when this
        // build indexes markers differently than the enumeration; the name
        // fallback below covers that.
        if (apis.GetRegionOrMarker && apis.GetSetRegionOrMarkerInfo_String)
        {
            if (void* marker = apis.GetRegionOrMarker(proj, i, nullptr))
            {
                char guid[128] = {};
                if (apis.GetSetRegionOrMarkerInfo_String(proj, marker, "GUID", guid, false))
                    region.guid = juce::String(juce::CharPointer_UTF8(guid));
            }
        }
        // Better than nothing, and stable as long as nobody renames it.
        // Unnamed regions fall back to the number instead: they would all
        // share the key "name:" and stop being distinguishable at all.
        if (region.guid.isEmpty())
            region.guid = region.name.isNotEmpty() ? "name:" + region.name
                                                   : "index:" + juce::String(region.index);

        out.push_back(region);
    }
    return out;
}

namespace
{
    // Tag identifiers vary by container, so each field is looked up under
    // every spelling REAPER might report for it.
    const char* kArtistTags[] = { "ID3:TPE1", "VORBIS:ARTIST", "INFO:IART", "XMP:dm/artist", nullptr };
    const char* kAlbumTags[]  = { "ID3:TALB", "VORBIS:ALBUM",  "INFO:IPRD", "XMP:dm/album",  nullptr };
    const char* kTitleTags[]  = { "ID3:TIT2", "VORBIS:TITLE",  "INFO:INAM", "XMP:dc/title",  nullptr };
    const char* kTrackTags[]  = { "ID3:TRCK", "VORBIS:TRACKNUMBER", "INFO:ITRK", nullptr };
    // Only tags for these two: no filename convention carries them, so an
    // untagged source simply leaves them out of song.ini.
    const char* kGenreTags[]  = { "ID3:TCON", "VORBIS:GENRE", "INFO:IGNR", nullptr };
    const char* kYearTags[]   = { "ID3:TDRC", "ID3:TYER", "VORBIS:DATE", "INFO:ICRD", nullptr };

    // The convention is "Artist - Album - NN - Title" with spaced dashes.
    // Splitting on the bare character would tear apart any working filename
    // that merely contains a hyphen and let the fragments pose as metadata, so
    // the separator has to be the spaced form.
    const juce::String kFieldSeparator = " - ";

    juce::StringArray splitOnSeparator(const juce::String& text)
    {
        juce::StringArray parts;
        int from = 0;
        for (;;)
        {
            int at = text.indexOf(from, kFieldSeparator);
            if (at < 0) { parts.add(text.substring(from).trim()); break; }
            parts.add(text.substring(from, at).trim());
            from = at + kFieldSeparator.length();
        }
        return parts;
    }

    /** Single value if every non-empty entry agrees, otherwise empty. */
    juce::String consensus(const juce::StringArray& values, bool& conflicted)
    {
        juce::StringArray distinct;
        for (const auto& v : values)
            if (v.isNotEmpty() && !distinct.contains(v, true))
                distinct.add(v);

        conflicted = distinct.size() > 1;
        return distinct.size() == 1 ? distinct[0] : juce::String();
    }
}

juce::StringArray ChartExporter::ChartName::missingFields() const
{
    juce::StringArray missing;
    if (artist.isEmpty()) missing.add("artist");
    if (album.isEmpty())  missing.add("album");
    if (track.isEmpty())  missing.add("track");
    if (title.isEmpty())  missing.add("title");
    return missing;
}

bool ChartExporter::ChartName::complete() const
{
    return missingFields().isEmpty();
}

juce::String ChartExporter::ChartName::folderName() const
{
    if (!complete()) return {};

    // Track numbers are padded to two digits in the output regardless of how
    // they arrived, since that is the shape charts are published in.
    juce::String number = track.trim();
    if (number.containsOnly("0123456789") && number.length() < 2)
        number = number.paddedLeft('0', 2);

    return artist.trim() + kFieldSeparator + album.trim()
         + kFieldSeparator + number + kFieldSeparator + title.trim();
}

std::vector<ChartExporter::SourceClaim> ChartExporter::claimsUnder(const TimeRange& range) const
{
    std::vector<SourceClaim> claims;
    void* proj = project();
    if (!proj || !range.exists()) return claims;
    if (!apis.CountMediaItems || !apis.GetMediaItem || !apis.GetActiveTake
        || !apis.GetMediaItemTake_Source || !apis.GetMediaSourceFileName
        || !apis.GetMediaItemInfo_Value)
        return claims;

    auto readTag = [this](void* source, const char* const* ids) -> juce::String
    {
        if (!apis.GetMediaFileMetadata) return {};
        for (int i = 0; ids[i] != nullptr; ++i)
        {
            char buf[1024] = {};
            if (apis.GetMediaFileMetadata(source, ids[i], buf, sizeof(buf)) > 0)
            {
                juce::String value = juce::String(juce::CharPointer_UTF8(buf)).trim();
                if (value.isNotEmpty() && value != "[Binary data]") return value;
            }
        }
        return {};
    };

    int count = apis.CountMediaItems(proj);
    for (int i = 0; i < count; ++i)
    {
        void* item = apis.GetMediaItem(proj, i);
        if (!item) continue;

        double pos = apis.GetMediaItemInfo_Value(item, "D_POSITION");
        double len = apis.GetMediaItemInfo_Value(item, "D_LENGTH");
        if (std::min(pos + len, range.endSec) - std::max(pos, range.startSec) <= 0.0)
            continue;

        void* take = apis.GetActiveTake(item);
        if (!take) continue;
        void* source = apis.GetMediaItemTake_Source(take);
        if (!source) continue;

        char path[2048] = {};
        apis.GetMediaSourceFileName(source, path, sizeof(path));
        juce::File file{ juce::String(juce::CharPointer_UTF8(path)) };
        if (file.getFileName().isEmpty()) continue;
        if (file.getFileExtension().equalsIgnoreCase(".mid")) continue;   // MIDI names nothing

        SourceClaim claim;
        claim.file = file.getFullPathName();
        claim.stem = file.getFileNameWithoutExtension();

        // Tags win where present; the filename is the fallback shape.
        claim.artist = readTag(source, kArtistTags);
        claim.album  = readTag(source, kAlbumTags);
        claim.title  = readTag(source, kTitleTags);
        claim.track  = readTag(source, kTrackTags);
        claim.genre  = readTag(source, kGenreTags);
        // Dates arrive in every shape from "2026" to "2026-04-13T00:00", and
        // song.ini wants the year on its own.
        claim.year   = readTag(source, kYearTags).retainCharacters("0123456789").substring(0, 4);

        auto parts = splitOnSeparator(claim.stem);
        claim.conventional = parts.size() >= 4;
        if (claim.conventional)
        {
            juce::StringArray rest;
            for (int k = 3; k < parts.size(); ++k) rest.add(parts[k]);

            if (claim.artist.isEmpty()) claim.artist = parts[0];
            if (claim.album.isEmpty())  claim.album  = parts[1];
            if (claim.track.isEmpty())  claim.track  = parts[2];
            if (claim.title.isEmpty())  claim.title  = rest.joinIntoString(kFieldSeparator);
        }

        claims.push_back(claim);
    }

    return claims;
}

ChartExporter::ChartName ChartExporter::inferChartName(const TimeRange& range) const
{
    ChartName name;
    auto claims = claimsUnder(range);
    if (claims.empty()) return name;

    // Only files that say something about themselves get a vote. A raw mix
    // stem sitting under the same range is not evidence of anything, and
    // letting it vote would blank every field on a perfectly clear export.
    juce::StringArray artists, albums, tracks, titles, genres, years;
    for (const auto& c : claims)
    {
        name.sources.add(c.file);
        if (!c.claimsAnything()) continue;
        artists.add(c.artist);
        albums.add(c.album);
        tracks.add(c.track);
        titles.add(c.title);
        genres.add(c.genre);
        years.add(c.year);
    }

    // Disagreement means we do not know, so the field is left empty rather
    // than guessed at from whichever item happened to come first.
    const struct { const char* field; const juce::StringArray& votes; juce::String& out; } fields[] = {
        { "artist", artists, name.artist },
        { "album",  albums,  name.album },
        { "track",  tracks,  name.track },
        { "title",  titles,  name.title },
        { "genre",  genres,  name.genre },
        { "year",   years,   name.year },
    };

    for (const auto& f : fields)
    {
        bool conflict = false;
        f.out = consensus(f.votes, conflict);
        if (conflict) name.ambiguous.add(f.field);
    }

    return name;
}

namespace
{
    // Every render setting this touches, so the whole set can be put back
    // exactly as found rather than reset to some assumed default.
    const char* kNumericRenderKeys[] = {
        "RENDER_SETTINGS", "RENDER_BOUNDSFLAG", "RENDER_STARTPOS", "RENDER_ENDPOS",
        "RENDER_CHANNELS", "RENDER_SRATE", "RENDER_ADDTOPROJ", "RENDER_TAILFLAG",
        nullptr
    };
    const char* kStringRenderKeys[] = { "RENDER_FILE", "RENDER_PATTERN", "RENDER_FORMAT", nullptr };

    constexpr int kRenderActionId = 41824;   // render with last settings, auto-close

    // Room for any string render setting: a full output path, a pattern, a format code.
    constexpr int kRenderSettingBufferSize = 4096;
}

ChartExporter::RenderResult ChartExporter::renderSongAudio(const TimeRange& range,
                                                           const juce::File& folder,
                                                           const juce::String& formatCode) const
{
    RenderResult result;
    void* proj = project();

    if (!proj || !apis.GetSetProjectInfo || !apis.GetSetProjectInfo_String || !apis.Main_OnCommand)
    { result.message = "render APIs unavailable"; return result; }

    if (!range.exists())
    { result.message = "no time selection to render"; return result; }

    if (formatCode.isEmpty())
    { result.message = "no audio format chosen"; return result; }

    folder.createDirectory();

    // --- save ---------------------------------------------------------------
    std::vector<double> numericBackup;
    for (int i = 0; kNumericRenderKeys[i]; ++i)
        numericBackup.push_back(apis.GetSetProjectInfo(proj, kNumericRenderKeys[i], 0.0, false));

    std::vector<juce::String> stringBackup;
    for (int i = 0; kStringRenderKeys[i]; ++i)
    {
        char buf[kRenderSettingBufferSize] = {};
        apis.GetSetProjectInfo_String(proj, kStringRenderKeys[i], buf, false);
        stringBackup.push_back(juce::String(juce::CharPointer_UTF8(buf)));
    }

    auto setString = [&](const char* key, const juce::String& value)
    {
        std::vector<char> buf(kRenderSettingBufferSize, 0);
        value.copyToUTF8(buf.data(), (int)buf.size());
        return apis.GetSetProjectInfo_String(proj, key, buf.data(), true);
    };

    auto restore = [&]()
    {
        for (int i = 0; kNumericRenderKeys[i]; ++i)
            apis.GetSetProjectInfo(proj, kNumericRenderKeys[i], numericBackup[(size_t)i], true);
        for (int i = 0; kStringRenderKeys[i]; ++i)
            setString(kStringRenderKeys[i], stringBackup[(size_t)i]);
    };

    // --- configure ----------------------------------------------------------
    // Explicit start/end rather than "use the time selection", so the render is
    // pinned to the range we resolved even if the selection moves.
    apis.GetSetProjectInfo(proj, "RENDER_SETTINGS",  0.0, true);   // master mix
    apis.GetSetProjectInfo(proj, "RENDER_BOUNDSFLAG", 0.0, true);  // custom bounds
    apis.GetSetProjectInfo(proj, "RENDER_STARTPOS", range.startSec, true);
    apis.GetSetProjectInfo(proj, "RENDER_ENDPOS",   range.endSec, true);
    apis.GetSetProjectInfo(proj, "RENDER_CHANNELS", 2.0, true);
    apis.GetSetProjectInfo(proj, "RENDER_SRATE",    0.0, true);    // project rate
    apis.GetSetProjectInfo(proj, "RENDER_ADDTOPROJ", 0.0, true);   // do not re-import
    apis.GetSetProjectInfo(proj, "RENDER_TAILFLAG", 0.0, true);    // no tail

    setString("RENDER_FILE", folder.getFullPathName());
    setString("RENDER_PATTERN", "song");
    setString("RENDER_FORMAT", formatCode);

    // --- verify before firing ----------------------------------------------
    juce::String targets;
    {
        char buf[8192] = {};
        if (apis.GetSetProjectInfo_String(proj, "RENDER_TARGETS", buf, false))
            targets = juce::String(juce::CharPointer_UTF8(buf));
    }
    log("[render] format '" + formatCode + "'  bounds "
        + juce::String(range.startSec, 3) + "s to " + juce::String(range.endSec, 3)
        + "s\n[render] targets: " + (targets.isEmpty() ? "(none reported)" : targets));

    if (targets.isEmpty())
    {
        restore();
        result.message = "REAPER reported no render target, refusing to fire";
        return result;
    }

    result.output = juce::File(targets.upToFirstOccurrenceOf(";", false, false).trim());

    // Folder mode writes into the destination without clearing it, so a format change would
    // leave both files behind. Cleared here rather than while staging, so a song whose render
    // never runs keeps its old audio, and a file missing afterwards can only mean this render
    // was cancelled or failed.
    for (int i = 0; kAudioFileNames[i] != nullptr; ++i)
    {
        auto stale = folder.getChildFile(kAudioFileNames[i]);
        if (stale.existsAsFile() && stale.deleteFile())
            log("[export] removed previous " + stale.getFileName());
    }

    // --- fire ---------------------------------------------------------------
    apis.Main_OnCommand(kRenderActionId, 0);
    restore();

    if (!result.output.existsAsFile())
    {
        result.message = "render cancelled or produced nothing at " + result.output.getFullPathName();
        return result;
    }

    result.ok = true;
    result.message = "rendered " + juce::File::descriptionOfSizeInBytes(result.output.getSize())
                   + " to " + result.output.getFileName();
    return result;
}

juce::StringPairArray ChartExporter::songIniValues(const TimeRange& range,
                                                   const ExportOptions& options,
                                                   const ChartMidiWriter::Result& midi) const
{
    juce::StringPairArray values;

    // name, artist and charter are the three a chart cannot load without.
    values.set("name", options.title);
    values.set("artist", options.artist);
    values.set("album", options.album);
    values.set("genre", options.genre);
    values.set("year", options.year);
    values.set("album_track", options.track);
    values.set("charter", options.charter);
    values.set("icon", options.icon);

    const bool hasDrums = std::any_of(midi.trackNames.begin(), midi.trackNames.end(),
                                      ChartExportRules::isDrumTrackName);
    if (hasDrums)
    {
        // Both written, always, and pro is the default for anything that is
        // not 5-lane.
        //
        // In .mid a 4-lane note is a cymbal and a tom marker is what turns it
        // into a tom, so every 4-lane chart authored here is a pro chart by
        // construction. Leaving the tag off lets the game fall back to
        // looking for tom markers, and a chart that happens to be all cymbals
        // has none to find: it loads as plain 4-lane and the cymbals stop
        // working. That is not hypothetical, it is what happened to Mirrored.
        values.set("pro_drums", options.fiveLaneDrums ? "0" : "1");
        values.set("five_lane_drums", options.fiveLaneDrums ? "1" : "0");
        values.set("diff_drums", juce::String(options.diffDrums));
        values.set("diff_drums_real", juce::String(options.diffDrumsReal));
    }

    // Its own tier, and its own track, so it is asked about separately from
    // whether there are 4-lane drums at all.
    const bool hasElite = std::any_of(midi.trackNames.begin(), midi.trackNames.end(),
                                      [](const juce::String& t)
                                      { return t.equalsIgnoreCase("PART ELITE_DRUMS"); });
    if (hasElite)
        values.set("diff_elite_drums", juce::String(options.diffEliteDrums));

    // Metadata only as far as the games are concerned, but chart_validate
    // checks it against the audio, which is what catches a render and a range
    // that disagree.
    values.set("song_length", juce::String(juce::roundToInt(range.length() * 1000.0)));

    return values;
}

ChartExporter::IniResult ChartExporter::writeSongIni(const juce::File& folder,
                                                     const juce::StringPairArray& values) const
{
    IniResult result;
    result.output = folder.getChildFile("song.ini");

    juce::String ini;
    ini << "[Song]\n";
    for (const auto& key : values.getAllKeys())
        ini << key << " = " << values[key] << "\n";

    if (!result.output.replaceWithText(ini, false, false, "\n"))
    {
        result.message = "could not write " + result.output.getFullPathName();
        return result;
    }

    result.ok = true;
    result.message = "wrote song.ini, " + juce::String(values.size()) + " keys";
    return result;
}

juce::StringArray ChartExporter::chartTrackNames()
{
    // The ones with notes in them. A named track with nothing on it is an
    // intention, and the export window reports what the project has.
    ChartMidiWriter writer(provider);
    return writer.populatedTrackNames();
}

juce::StringArray ChartExporter::chartTrackNamesIn(const TimeRange& range)
{
    ChartMidiWriter writer(provider);
    return writer.populatedTrackNames(range.startSec, range.endSec);
}

ChartMidiWriter::DrumProfile ChartExporter::drumProfile(const TimeRange& range)
{
    ChartMidiWriter writer(provider);
    return writer.analyseDrums(range.startSec, range.endSec);
}

juce::String ChartExporter::createRegion(const TimeRange& range, const juce::String& name)
{
    void* proj = project();
    if (!proj || !apis.AddProjectMarker2 || !range.exists()) return {};

    // wantidx -1 lets REAPER pick the number; colour 0 leaves it default so it
    // looks like a region the user made, because from here on it is one.
    if (apis.AddProjectMarker2(proj, true, range.startSec, range.endSec,
                               name.toRawUTF8(), -1, 0) < 0)
        return {};

    if (apis.Undo_OnStateChange) apis.Undo_OnStateChange("Chartchotic: Add chart region");

    // AddProjectMarker2 hands back the displayed number, not the index the
    // GUID lookup wants, so the new region is found by where it sits.
    for (const auto& region : regions())
        if (std::abs(region.startSec - range.startSec) < kRegionMatchToleranceSec
            && std::abs(region.endSec - range.endSec) < kRegionMatchToleranceSec
            && region.name == name)
            return region.guid;

    return {};
}

juce::File ChartExporter::existingAudio(const juce::File& folder)
{
    for (int i = 0; kAudioFileNames[i] != nullptr; ++i)
    {
        auto file = folder.getChildFile(kAudioFileNames[i]);
        if (file.existsAsFile()) return file;
    }
    return {};
}

juce::Array<juce::File> ChartExporter::artworkSearchPaths(const TimeRange& range) const
{
    juce::Array<juce::File> paths;

    // Beside the project first: art that belongs to this chart lives with the
    // chart. The album's own folder second, since a whole album shares one
    // cover and that is where it will already be sitting.
    auto dir = projectDirectory();
    if (dir.isNotEmpty()) paths.addIfNotAlreadyThere(juce::File(dir));

    for (const auto& claim : claimsUnder(range))
    {
        auto parent = juce::File(claim.file).getParentDirectory();
        if (parent.isDirectory()) paths.addIfNotAlreadyThere(parent);
    }

    return paths;
}

namespace
{
    void logResult(bool ok, const juce::String& message)
    {
        ChartExporter::log(juce::String("[export] ") + (ok ? "OK " : "FAILED ") + message);
    }
}

ChartExporter::StagedChart ChartExporter::stageChart(const SongExport& song)
{
    const auto& options = song.options;

    StagedChart staged;
    staged.name = options.folderName;
    staged.range = song.range;
    staged.options = &options;

    if (!song.range.plausible())      { staged.failure = "range too short"; return staged; }
    if (!options.nameable() || options.folderName.isEmpty())
                                      { staged.failure = "needs a title and an artist"; return staged; }
    if (!options.rated())             { staged.failure = "needs a difficulty rating"; return staged; }

    const juce::File root = options.destinationRoot.getFullPathName().isNotEmpty()
                              ? options.destinationRoot : exportRoot();
    if (root.getFullPathName().isEmpty())
    {
        staged.failure = "nowhere to export to, project has no folder";
        return staged;
    }

    // In .sng mode the loose files are staging rather than output, so they are
    // assembled somewhere temporary and the container is the only thing that
    // lands beside the project.
    staged.destination = root.getChildFile(options.folderName + (options.packAsSng ? ".sng" : ""));
    staged.staging = options.packAsSng
        ? juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("chartchotic-export").getChildFile(options.folderName)
        : root.getChildFile(options.folderName);

    // Only ever recursive on our own temp staging: a stale file left behind
    // from a previous run would otherwise get packed into the container.
    if (options.packAsSng && staged.staging.isAChildOf(juce::File::getSpecialLocation(juce::File::tempDirectory)))
        staged.staging.deleteRecursively();

    staged.staging.createDirectory();
    log("=== export: " + options.folderName + (options.packAsSng ? " (.sng)" : " (folder)") + " ===");

    auto midi = writeNotesMidi(song.range, staged.staging, options.title);
    logResult(midi.ok, midi.message);
    if (midi.detail.isNotEmpty()) log(midi.detail.trimEnd());
    if (!midi.ok)
    {
        staged.failure = midi.message;
        return staged;
    }

    // Artwork keeps its own extension: the games accept png and jpg, and
    // renaming a jpg to .png makes a file nothing will open.
    auto copyArt = [&staged](const juce::File& source, const juce::String& stem)
    {
        if (!source.existsAsFile()) return juce::String();
        auto target = staged.staging.getChildFile(stem + source.getFileExtension().toLowerCase());
        if (!source.copyFileTo(target))
            return "could not copy " + source.getFileName();
        return juce::String();
    };

    for (const auto& art : { std::make_pair(options.albumArt, juce::String("album")),
                             std::make_pair(options.backgroundArt, juce::String("background")) })
    {
        auto failure = copyArt(art.first, art.second);
        if (failure.isNotEmpty()) log("[export] " + failure);
    }

    // Only when nothing was picked: a background someone chose beats one
    // derived from the cover.
    if (options.generateBackground && !options.backgroundArt.existsAsFile()
        && options.albumArt.existsAsFile())
    {
        const bool made = BackgroundGenerator::writeTo(staged.staging.getChildFile("background.png"),
                                                       options.albumArt, options.backgroundOptions);
        log(juce::String("[export] ") + (made ? "generated background from album art"
                                              : "could not generate a background"));
    }

    staged.iniValues = songIniValues(song.range, options, midi);

    // A .sng carries these as its metadata section, so writing song.ini into
    // the staging folder would only pack a file the format has no slot for.
    if (!options.packAsSng)
    {
        auto ini = writeSongIni(staged.staging, staged.iniValues);
        logResult(ini.ok, ini.message);
    }

    staged.needsAudio = options.renderAudio;

    if (!options.renderAudio && options.packAsSng)
    {
        // The staging folder is empty every time in .sng mode, so audio being
        // reused has to be copied back in or the container ships without it.
        auto previous = existingAudio(root.getChildFile(options.folderName));
        if (previous.existsAsFile() && previous.copyFileTo(staged.staging.getChildFile(previous.getFileName())))
            log("[export] reused " + previous.getFileName());
        else
            staged.failure = "no audio to reuse, render it once first";
    }

    return staged;
}

void ChartExporter::finishChart(StagedChart& staged)
{
    if (!staged.ok() || staged.options == nullptr) return;
    if (!staged.options->packAsSng) return;

    std::vector<SngPacker::Entry> entries;
    for (const auto& file : staged.staging.findChildFiles(juce::File::findFiles, false))
        entries.push_back({ file.getFileName().toLowerCase(), file });

    auto packed = SngPacker::pack(staged.destination, staged.iniValues, entries);
    logResult(packed.ok, packed.message);

    staged.staging.deleteRecursively();
    if (!packed.ok) staged.failure = packed.message;
}

ChartExporter::BatchOutcome ChartExporter::runBatch(const std::vector<SongExport>& songs)
{
    BatchOutcome outcome;
    if (songs.empty())
    {
        outcome.message = "nothing selected to export";
        return outcome;
    }

    // Phase one: every chart, for every song. Cheap, and it means a bad title
    // or a missing rating is reported before anything slow starts.
    std::vector<StagedChart> staged;
    staged.reserve(songs.size());
    for (const auto& song : songs)
        staged.push_back(stageChart(song));

    // Phase two: the audio, which is the half that blocks REAPER. Songs whose
    // audio is already on disk never get here.
    // Each render is its own REAPER dialog, so cancelling one would otherwise just open the
    // next. The first render that comes back empty, cancelled or failed, stops the rest: the
    // usual cause (levels, a muted track, the wrong format) would spoil every one after it.
    int rendered = 0;
    bool stopped = false;
    int skipped = 0;
    for (auto& chart : staged)
    {
        if (!chart.ok() || !chart.needsAudio) continue;

        // A chart without its audio is still worth keeping, so these are
        // reported rather than treated as a failed export.
        if (stopped) { ++skipped; continue; }

        auto result = renderSongAudio(chart.range, chart.staging, chart.options->audioFormatCode);
        logResult(result.ok, result.message);
        if (result.ok) ++rendered;
        else
        {
            outcome.failures.add(chart.name + ": audio failed, " + result.message);
            stopped = true;
            log("[export] stopping renders, the rest keep their charts without new audio");
        }
    }
    if (skipped > 0)
        outcome.failures.add(juce::String(skipped) + (skipped == 1 ? " song" : " songs")
                             + " not rendered after that, charts written without new audio");

    // A song exported from a bare time selection becomes a region, so the
    // next export is a tickbox rather than setting the selection up again.
    for (size_t i = 0; i < staged.size(); ++i)
    {
        if (!staged[i].ok() || songs[i].regionGuid.isNotEmpty()) continue;

        auto guid = createRegion(songs[i].range, songs[i].options.title);
        if (guid.isNotEmpty())
        {
            outcome.createdRegions.set(songs[i].options.folderName, guid);
            log("[export] made a region for " + songs[i].options.title);
        }
    }

    // Phase three: packing, which has to come after the audio exists.
    int written = 0;
    for (auto& chart : staged)
    {
        finishChart(chart);
        if (chart.ok())
        {
            ++written;
            outcome.outputs.add(chart.destination);
        }
        else
        {
            outcome.failures.add(chart.name.isNotEmpty() ? chart.name + ": " + chart.failure
                                                         : chart.failure);
        }
    }

    outcome.ok = written > 0;
    outcome.message = juce::String(written) + " of " + juce::String((int)songs.size())
                    + (songs.size() == 1 ? " chart" : " charts") + " written, "
                    + juce::String(rendered) + " rendered";
    return outcome;
}

ChartExporter::ExportOutcome ChartExporter::runExport(const TimeRange& range,
                                                      const ExportOptions& options)
{
    auto batch = runBatch({ SongExport{ range, options, {} } });

    ExportOutcome outcome;
    outcome.ok = batch.ok;
    outcome.message = batch.failures.isEmpty() ? batch.message
                                               : batch.failures.joinIntoString("; ");
    outcome.output = batch.outputs.isEmpty() ? juce::File() : batch.outputs.getFirst();
    return outcome;
}

juce::File ChartExporter::exportRoot() const
{
    auto dir = projectDirectory();
    if (dir.isEmpty()) return {};
    return juce::File(dir).getChildFile("export");
}

juce::String ChartExporter::projectDirectory() const
{
    // Deliberately not GetProjectPathEx: that returns the media folder, which
    // for this project is .../lockslip/Media. The chart belongs beside the RPP,
    // so ask EnumProjects for the project file itself and take its parent.
    if (!getReaperApi) return {};

    using EnumProjectsFn = void* (*)(int, char*, int);
    auto enumProjects = (EnumProjectsFn)getReaperApi("EnumProjects");
    if (!enumProjects) return {};

    char path[2048] = {};
    if (!enumProjects(-1, path, sizeof(path))) return {};

    juce::File projectFile{ juce::String(juce::CharPointer_UTF8(path)) };
    if (projectFile.getFullPathName().isEmpty()) return {};
    return projectFile.getParentDirectory().getFullPathName();
}

juce::String ChartExporter::describeContext() const
{
    juce::String out;
    out << "[export] available=" << (available() ? "yes" : "no") << "\n";

    if (!available())
    {
        out << "[export] required REAPER APIs missing, cannot export\n";
        return out;
    }

    out << "[export] project dir: " << projectDirectory() << "\n";

    auto compressed = compressedSinks();
    out << "[export] " << (int)compressed.size() << " sinks usable for song audio\n";
    for (const auto& s : compressed)
        out << "    " << s.readableFourcc() << " -> RENDER_FORMAT '" << s.formatCode()
            << "'   " << s.description << "\n";

    auto sel = timeSelection();
    if (!sel.exists())
        out << "[export] NO TIME SELECTION\n";
    else if (!sel.plausible())
        out << "[export] time selection only " << juce::String(sel.length(), 3)
            << "s, under the " << juce::String(kMinimumExportSeconds, 1)
            << "s minimum — treating as leftover, not a deliberate range\n";
    else
        out << "[export] time selection " << juce::String(sel.startSec, 3) << "s to "
            << juce::String(sel.endSec, 3) << "s (" << juce::String(sel.length(), 3) << "s)\n";

    auto claims = claimsUnder(sel);
    out << "[export] " << (int)claims.size() << " audio items under the range\n";
    for (const auto& c : claims)
    {
        out << "    " << c.stem << (c.claimsAnything() ? "" : "   (no claim, ignored)") << "\n";
        if (c.claimsAnything())
            out << "        artist '" << c.artist << "'  album '" << c.album
                << "'  track '" << c.track << "'  title '" << c.title << "'\n";
    }

    auto name = inferChartName(sel);
    if (!name.ambiguous.isEmpty())
        out << "[export] left blank, sources disagree: "
            << name.ambiguous.joinIntoString(", ") << "\n";

    out << "[export] proposed  artist '" << name.artist << "'  album '" << name.album
        << "'  track '" << name.track << "'  title '" << name.title << "'\n";

    auto missing = name.missingFields();
    if (!missing.isEmpty())
        out << "[export] needs filling in: " << missing.joinIntoString(", ") << "\n";
    else
        out << "[export] would write to: "
            << exportRoot().getChildFile(name.folderName()).getFullPathName() << "\n";

    auto rgns = regions();
    out << "[export] " << (int)rgns.size() << " regions\n";
    for (const auto& r : rgns)
        out << "    " << r.index << "  " << juce::String(r.startSec, 3) << "s to "
            << juce::String(r.endSec, 3) << "s  " << r.name << "\n";

    return out;
}
