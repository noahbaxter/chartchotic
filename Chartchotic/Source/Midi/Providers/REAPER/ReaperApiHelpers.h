/*
  ==============================================================================

    ReaperApiHelpers.h
    Header-only utility for common REAPER API patterns

    Consolidates repeated patterns for getting projects, tracks, and handling
    common REAPER API calls to eliminate duplication across provider classes.

  ==============================================================================
*/

#pragma once

#include <functional>
#include <JuceHeader.h>

/**
 * Comprehensive struct holding all REAPER API functions used across the plugin.
 * This is the single source of truth for all REAPER API function pointers.
 * Individual classes load only what they need, or can use this struct for everything.
 */
struct ReaperAPIs
{
    // Project/timeline functions.
    //
    // There is no GetCurrentProject in the REAPER API. A null project means "the current one"
    // to every call that takes one, which is how the rest of this plugin asks for it, so
    // nothing here needs to look one up. This used to hold a GetCurrentProject resolved from
    // EnumProjects and declared as taking no arguments; EnumProjects takes (int, char*, int)
    // and writes a filename into that char*, so the first code to call it wrote through a
    // garbage pointer and took REAPER down with it.

    // Track/item enumeration functions
    void* (*GetTrack)(void*, int) = nullptr;

    // Track enumeration and creation, for finding or making the EVENTS track.
    int  (*CountTracks)(void* proj) = nullptr;
    void (*InsertTrackAtIndex)(int idx, bool wantDefaults) = nullptr;
    bool (*GetSetMediaTrackInfo_String)(void* tr, const char* parmname,
                                        char* stringNeedBig, bool setNewValue) = nullptr;
    bool (*GetSetMediaItemTakeInfo_String)(void* tk, const char* parmname,
                                           char* stringNeedBig, bool setNewValue) = nullptr;
    void (*TrackList_AdjustWindows)(bool isMinor) = nullptr;
    int (*CountMediaItems)(void* proj) = nullptr;
    void* (*GetMediaItem)(void* proj, int itemidx) = nullptr;
    void* (*GetActiveTake)(void* item) = nullptr;
    void* (*GetMediaItemTake_Track)(void* take) = nullptr;
    int (*CountTrackMediaItems)(void* track) = nullptr;
    void* (*GetTrackMediaItem)(void* track, int itemidx) = nullptr;

    // Item selection / action invocation (used by lazy item consolidation)
    void (*Main_OnCommand)(int command, int flag) = nullptr;
    void (*SetMediaItemSelected)(void* item, bool selected) = nullptr;
    bool (*IsMediaItemSelected)(void* item) = nullptr;
    int (*CountSelectedMediaItems)(void* proj) = nullptr;
    void* (*GetSelectedMediaItem)(void* proj, int selitem) = nullptr;

    // Master playrate, for the speed control. Preserve pitch has no API call of its own, only
    // a native action, which is found by name through the action list.
    double (*Master_GetPlayRate)(void* project) = nullptr;
    void   (*CSurf_OnPlayRateChange)(double playrate) = nullptr;
    int    (*GetToggleCommandState)(int command_id) = nullptr;
    void*  (*SectionFromUniqueID)(int uniqueID) = nullptr;
    int    (*kbd_enumerateActions)(void* section, int idx, const char** nameOut) = nullptr;

    // Audio accessors, for reading a track's samples to draw the waveform.
    //
    // A track accessor reads that track's own media items, NOT the audio routed through it,
    // so there is deliberately no master accessor here: the master carries the whole mix and
    // reads as silence, which cost a round of "why is the waveform flat" to find out.
    //
    // Accessors are MAIN THREAD ONLY: create, sample and destroy all have to happen on the
    // message thread, which is why the peak cache is built there and only the finished peaks
    // cross to anything else.
    void* (*CreateTrackAudioAccessor)(void* track) = nullptr;
    void (*DestroyAudioAccessor)(void* accessor) = nullptr;
    // Samples come back interleaved and pre-FX. Returns 0 for no audio, 1 for audio, -1 on error.
    int (*GetAudioAccessorSamples)(void* accessor, int samplerate, int numchannels,
                                   double starttime_sec, int numsamplesperchannel,
                                   double* samplebuffer) = nullptr;
    double (*GetAudioAccessorStartTime)(void* accessor) = nullptr;
    double (*GetAudioAccessorEndTime)(void* accessor) = nullptr;
    // How long the project runs. The master holds no media items of its own, so its accessor
    // reports an empty extent even though it carries the whole mix; this is what says how far
    // there actually is to read.
    double (*GetProjectLength)(void* proj) = nullptr;
    // Says the underlying audio moved without updating the accessor, so the cache can decide
    // whether a rebuild is worth it. ValidateState is what actually reloads it.
    bool (*AudioAccessorStateChanged)(void* accessor) = nullptr;
    bool (*AudioAccessorValidateState)(void* accessor) = nullptr;

    // Playback state functions
    double (*GetPlayPosition2Ex)(void* proj) = nullptr;
    double (*GetCursorPositionEx)(void* proj) = nullptr;
    int (*GetPlayState)() = nullptr;

    // MIDI note functions
    int (*MIDI_CountEvts)(void* take, int* notecnt, int* ccevtcnt, int* textsyxevtcnt) = nullptr;
    bool (*MIDI_GetNote)(void* take, int noteidx, bool* selected, bool* muted,
                        double* startppq, double* endppq, int* chan, int* pitch, int* vel) = nullptr;
    bool (*MIDI_GetTextSysexEvt)(void* take, int textsyxevtidx, bool* selectedOut, bool* mutedOut,
                                 double* ppqposOut, int* typeOut, char* msgOut, int* msgOut_sz) = nullptr;
    double (*MIDI_GetProjQNFromPPQPos)(void* take, double ppqpos) = nullptr;
    bool (*MIDI_GetTrackHash)(void* track, bool notesonly, char* hashOut, int hashOut_sz) = nullptr;

    // MIDI write functions (optional — not required for read-only mode)
    bool (*MIDI_InsertNote)(void* take, bool selected, bool muted,
                            double startppqpos, double endppqpos,
                            int chan, int pitch, int vel,
                            const bool* noSortInOptional) = nullptr;
    bool (*MIDI_DeleteNote)(void* take, int noteidx) = nullptr;
    bool (*MIDI_SetNote)(void* take, int noteidx,
                         const bool* selectedInOptional, const bool* mutedInOptional,
                         const double* startppqposInOptional, const double* endppqposInOptional,
                         const int* chanInOptional, const int* pitchInOptional,
                         const int* velInOptional,
                         const bool* noSortInOptional) = nullptr;
    void (*MIDI_Sort)(void* take) = nullptr;
    void (*MIDI_DisableSort)(void* take) = nullptr;
    double (*MIDI_GetPPQPosFromProjQN)(void* take, double projqn) = nullptr;

    // MIDI item extents — the correct way to resize MIDI items (handles PPQ
    // mapping internally, unlike SetMediaItemInfo_Value("D_POSITION") which corrupts it).
    bool (*MIDI_SetItemExtents)(void* item, double startQN, double endQN) = nullptr;

    // Media item info accessors
    double (*GetMediaItemInfo_Value)(void* item, const char* parmname) = nullptr;
    bool   (*SetMediaItemInfo_Value)(void* item, const char* parmname, double newvalue) = nullptr;

    // Create a new (empty) MIDI item on a track — used when writing to a track
    // that has no MIDI items at all.
    void* (*CreateNewMIDIItemInProj)(void* track, double starttime, double endtime,
                                     const bool* qnInOptional) = nullptr;

    // Text event write functions — chart-level switches are FF 01 text events,
    // not notes.
    bool (*MIDI_InsertTextSysexEvt)(void* take, bool selected, bool muted, double ppqpos,
                                    int type, const char* bytestr, int bytestr_sz) = nullptr;
    bool (*MIDI_DeleteTextSysexEvt)(void* take, int textsyxevtidx) = nullptr;

    // Render/export. REAPER has no direct "render now" call, so exporting means
    // writing the project's render settings, firing the render action, and
    // putting the user's settings back.
    double (*GetSetProjectInfo)(void* proj, const char* desc, double value, bool is_set) = nullptr;
    bool (*GetSetProjectInfo_String)(void* proj, const char* desc,
                                     char* valuestrNeedBig, bool is_set) = nullptr;
    void (*GetProjectPathEx)(void* proj, char* bufOut, int bufOut_sz) = nullptr;
    int  (*ResolveRenderPattern)(void* proj, const char* path, const char* pattern,
                                 char* targets, int targets_sz) = nullptr;

    // Sink enumeration: the fourcc a format wants for RENDER_FORMAT is
    // discovered here rather than hardcoded, since which sinks exist depends on
    // the install.
    unsigned int (*PCM_Sink_Enum)(int idx, const char** descstrOut) = nullptr;
    const char*  (*PCM_Sink_GetExtension)(const char* data, int data_sz) = nullptr;

    // Source file behind a take. The audio item under the export range names
    // the chart, so nothing has to be typed in.
    void* (*GetMediaItemTake_Source)(void* take) = nullptr;
    void  (*GetMediaSourceFileName)(void* source, char* buf, int buf_sz) = nullptr;
    int   (*GetMediaFileMetadata)(void* source, const char* identifier,
                                  char* bufOut, int bufOut_sz) = nullptr;

    // Export bounds come from either the time selection or a region.
    void (*GetSet_LoopTimeRange2)(void* proj, bool isSet, bool isLoop,
                                  double* startOut, double* endOut, bool allowautoseek) = nullptr;
    int  (*CountProjectMarkers)(void* proj, int* num_markersOut, int* num_regionsOut) = nullptr;
    // Regions are created on export so a bare time selection becomes
    // something re-exportable. Optional: export still works without it.
    int  (*AddProjectMarker2)(void* proj, bool isrgn, double pos, double rgnend,
                              const char* name, int wantidx, int color) = nullptr;
    // Region identity that survives renaming and dragging. Newer than the
    // marker functions above, so it is allowed to be missing.
    //
    // Both take an opaque ProjectMarker*, not an index. Keep identical to
    // reaper_plugin_functions.h: a mismatch here is dereferenced by REAPER.
    void* (*GetRegionOrMarker)(void* proj, int index, const char* guidStr) = nullptr;
    bool (*GetSetRegionOrMarkerInfo_String)(void* proj, void* regionOrMarker,
                                            const char* parameterName,
                                            char* stringNeedBig, bool setNewValue) = nullptr;
    int  (*EnumProjectMarkers3)(void* proj, int idx, bool* isrgnOut, double* posOut,
                                double* rgnendOut, const char** nameOut,
                                int* markrgnindexnumberOut, int* colorOut) = nullptr;

    // Undo — only OnStateChange works reliably from plugin GUI threads.
    // BeginBlock2/EndBlock2 open a block that never closes from plugin context.
    void (*Undo_OnStateChange)(const char* descchange) = nullptr;

    // Project state
    void (*MarkProjectDirty)(void* proj) = nullptr;

    // Time mapping functions
    double (*TimeMap2_QNToTime)(void* proj, double qn) = nullptr;
    double (*TimeMap2_timeToQN)(void* proj, double tpos) = nullptr;
    double (*TimeMap2_timeToBeats)(void* proj, double tpos, int* measuresOut, int* cmlOut,
                                   double* fullbeatsOut, int* cdenomOut) = nullptr;
    double (*TimeMap_GetDividedBpmAtTime)(double time) = nullptr;

    // Tempo/time signature marker functions
    int (*CountTempoTimeSigMarkers)(void* proj) = nullptr;
    bool (*GetTempoTimeSigMarker)(void* proj, int idx, double* timepos, int* measurepos,
                                 double* beatpos, double* bpm, int* timesig_num, int* timesig_denom,
                                 bool* lineartempo) = nullptr;

    // Check if all critical APIs for basic operation loaded successfully
    bool isLoaded() const
    {
        return CountMediaItems != nullptr && GetMediaItem != nullptr &&
               GetActiveTake != nullptr && GetPlayPosition2Ex != nullptr &&
               GetCursorPositionEx != nullptr && GetPlayState != nullptr &&
               MIDI_CountEvts != nullptr && MIDI_GetNote != nullptr &&
               MIDI_GetProjQNFromPPQPos != nullptr && TimeMap2_QNToTime != nullptr &&
               TimeMap2_timeToBeats != nullptr;
    }

    // Check if write APIs loaded (optional — don't gate basic operation on these)
    bool writeApisLoaded() const
    {
        return MIDI_InsertNote != nullptr && MIDI_DeleteNote != nullptr &&
               MIDI_SetNote != nullptr && MIDI_Sort != nullptr &&
               MIDI_DisableSort != nullptr && MIDI_GetPPQPosFromProjQN != nullptr &&
               Undo_OnStateChange != nullptr && MarkProjectDirty != nullptr;
    }
};

class ReaperApiHelpers
{
public:
    // Get current REAPER project
    // Returns nullptr if EnumProjects is unavailable or fails
    static void* getProject(const std::function<void*(const char*)>& apiFunc)
    {
        if (!apiFunc)
            return nullptr;

        auto EnumProjects = (void*(*)(int, char*, int))apiFunc("EnumProjects");
        if (!EnumProjects)
            return nullptr;

        return EnumProjects(-1, nullptr, 0);
    }

    // Get track by index from project
    // Returns nullptr if GetTrack is unavailable or track not found
    static void* getTrack(std::function<void*(const char*)> apiFunc,
                         void* project,
                         int trackIndex)
    {
        if (!apiFunc || !project)
            return nullptr;

        auto GetTrack = (void*(*)(void*, int))apiFunc("GetTrack");
        if (!GetTrack)
            return nullptr;

        return GetTrack(project, trackIndex);
    }

    // Get track by index (convenience method that fetches project internally)
    // Returns nullptr if project cannot be fetched or track not found
    static void* getTrack(std::function<void*(const char*)> apiFunc, int trackIndex)
    {
        void* project = getProject(apiFunc);
        if (!project)
            return nullptr;

        return getTrack(apiFunc, project, trackIndex);
    }

    // Load all REAPER API functions from the REAPER extension
    // Returns true if all critical APIs loaded successfully
    static bool loadAPIs(std::function<void*(const char*)> apiFunc, ReaperAPIs& outAPIs)
    {
        if (!apiFunc)
            return false;

        // Track/item enumeration
        outAPIs.GetTrack = (void*(*)(void*, int))apiFunc("GetTrack");
        outAPIs.CountTracks = (int(*)(void*))apiFunc("CountTracks");
        outAPIs.InsertTrackAtIndex = (void(*)(int, bool))apiFunc("InsertTrackAtIndex");
        outAPIs.GetSetMediaTrackInfo_String = (bool(*)(void*, const char*, char*, bool))
            apiFunc("GetSetMediaTrackInfo_String");
        outAPIs.GetSetMediaItemTakeInfo_String = (bool(*)(void*, const char*, char*, bool))
            apiFunc("GetSetMediaItemTakeInfo_String");
        outAPIs.TrackList_AdjustWindows = (void(*)(bool))apiFunc("TrackList_AdjustWindows");
        outAPIs.CountMediaItems = (int(*)(void*))apiFunc("CountMediaItems");
        outAPIs.GetMediaItem = (void*(*)(void*, int))apiFunc("GetMediaItem");
        outAPIs.GetActiveTake = (void*(*)(void*))apiFunc("GetActiveTake");
        outAPIs.GetMediaItemTake_Track = (void*(*)(void*))apiFunc("GetMediaItemTake_Track");
        outAPIs.CountTrackMediaItems = (int(*)(void*))apiFunc("CountTrackMediaItems");
        outAPIs.GetTrackMediaItem = (void*(*)(void*, int))apiFunc("GetTrackMediaItem");

        // Item selection / action invocation (for item consolidation)
        outAPIs.Main_OnCommand = (void(*)(int, int))apiFunc("Main_OnCommand");
        outAPIs.SetMediaItemSelected = (void(*)(void*, bool))apiFunc("SetMediaItemSelected");
        outAPIs.IsMediaItemSelected = (bool(*)(void*))apiFunc("IsMediaItemSelected");
        outAPIs.CountSelectedMediaItems = (int(*)(void*))apiFunc("CountSelectedMediaItems");
        outAPIs.GetSelectedMediaItem = (void*(*)(void*, int))apiFunc("GetSelectedMediaItem");

        // Master playrate (speed control)
        outAPIs.Master_GetPlayRate = (double(*)(void*))apiFunc("Master_GetPlayRate");
        outAPIs.CSurf_OnPlayRateChange = (void(*)(double))apiFunc("CSurf_OnPlayRateChange");
        outAPIs.GetToggleCommandState = (int(*)(int))apiFunc("GetToggleCommandState");
        outAPIs.SectionFromUniqueID = (void*(*)(int))apiFunc("SectionFromUniqueID");
        outAPIs.kbd_enumerateActions = (int(*)(void*, int, const char**))apiFunc("kbd_enumerateActions");

        // Audio accessors (waveform)
        outAPIs.CreateTrackAudioAccessor = (void*(*)(void*))apiFunc("CreateTrackAudioAccessor");
        outAPIs.DestroyAudioAccessor = (void(*)(void*))apiFunc("DestroyAudioAccessor");
        outAPIs.GetAudioAccessorSamples =
            (int(*)(void*, int, int, double, int, double*))apiFunc("GetAudioAccessorSamples");
        outAPIs.GetAudioAccessorStartTime = (double(*)(void*))apiFunc("GetAudioAccessorStartTime");
        outAPIs.GetAudioAccessorEndTime = (double(*)(void*))apiFunc("GetAudioAccessorEndTime");
        outAPIs.GetProjectLength = (double(*)(void*))apiFunc("GetProjectLength");
        outAPIs.AudioAccessorStateChanged = (bool(*)(void*))apiFunc("AudioAccessorStateChanged");
        outAPIs.AudioAccessorValidateState = (bool(*)(void*))apiFunc("AudioAccessorValidateState");

        // Playback state
        outAPIs.GetPlayPosition2Ex = (double(*)(void*))apiFunc("GetPlayPosition2Ex");
        outAPIs.GetCursorPositionEx = (double(*)(void*))apiFunc("GetCursorPositionEx");
        outAPIs.GetPlayState = (int(*)())apiFunc("GetPlayState");

        // MIDI notes
        outAPIs.MIDI_CountEvts = (int(*)(void*, int*, int*, int*))apiFunc("MIDI_CountEvts");
        outAPIs.MIDI_GetNote = (bool(*)(void*, int, bool*, bool*, double*, double*, int*, int*, int*))apiFunc("MIDI_GetNote");
        outAPIs.MIDI_GetTextSysexEvt = (bool(*)(void*, int, bool*, bool*, double*, int*, char*, int*))apiFunc("MIDI_GetTextSysexEvt");
        outAPIs.MIDI_GetProjQNFromPPQPos = (double(*)(void*, double))apiFunc("MIDI_GetProjQNFromPPQPos");
        outAPIs.MIDI_GetTrackHash = (bool(*)(void*, bool, char*, int))apiFunc("MIDI_GetTrackHash");

        // Time mapping
        outAPIs.TimeMap2_QNToTime = (double(*)(void*, double))apiFunc("TimeMap2_QNToTime");
        outAPIs.TimeMap2_timeToQN = (double(*)(void*, double))apiFunc("TimeMap2_timeToQN");
        outAPIs.TimeMap2_timeToBeats = (double(*)(void*, double, int*, int*, double*, int*))apiFunc("TimeMap2_timeToBeats");
        outAPIs.TimeMap_GetDividedBpmAtTime = (double(*)(double))apiFunc("TimeMap_GetDividedBpmAtTime");

        // Tempo/time signature markers
        outAPIs.CountTempoTimeSigMarkers = (int(*)(void*))apiFunc("CountTempoTimeSigMarkers");
        outAPIs.GetTempoTimeSigMarker = (bool(*)(void*, int, double*, int*, double*, double*, int*, int*, bool*))
            apiFunc("GetTempoTimeSigMarker");

        // MIDI write (optional)
        outAPIs.MIDI_InsertNote = (bool(*)(void*, bool, bool, double, double, int, int, int, const bool*))
            apiFunc("MIDI_InsertNote");
        outAPIs.MIDI_DeleteNote = (bool(*)(void*, int))apiFunc("MIDI_DeleteNote");
        outAPIs.MIDI_SetNote = (bool(*)(void*, int, const bool*, const bool*, const double*, const double*,
                                        const int*, const int*, const int*, const bool*))
            apiFunc("MIDI_SetNote");
        outAPIs.MIDI_Sort = (void(*)(void*))apiFunc("MIDI_Sort");
        outAPIs.MIDI_DisableSort = (void(*)(void*))apiFunc("MIDI_DisableSort");
        outAPIs.MIDI_GetPPQPosFromProjQN = (double(*)(void*, double))apiFunc("MIDI_GetPPQPosFromProjQN");
        outAPIs.MIDI_SetItemExtents = (bool(*)(void*, double, double))apiFunc("MIDI_SetItemExtents");

        // Media item info / creation
        outAPIs.GetMediaItemInfo_Value = (double(*)(void*, const char*))apiFunc("GetMediaItemInfo_Value");
        outAPIs.SetMediaItemInfo_Value = (bool(*)(void*, const char*, double))apiFunc("SetMediaItemInfo_Value");
        outAPIs.CreateNewMIDIItemInProj = (void*(*)(void*, double, double, const bool*))
            apiFunc("CreateNewMIDIItemInProj");

        // Undo
        outAPIs.MIDI_InsertTextSysexEvt = (bool(*)(void*, bool, bool, double, int, const char*, int))
            apiFunc("MIDI_InsertTextSysexEvt");
        outAPIs.MIDI_DeleteTextSysexEvt = (bool(*)(void*, int))apiFunc("MIDI_DeleteTextSysexEvt");

        outAPIs.GetSetProjectInfo = (double(*)(void*, const char*, double, bool))
            apiFunc("GetSetProjectInfo");
        outAPIs.GetSetProjectInfo_String = (bool(*)(void*, const char*, char*, bool))
            apiFunc("GetSetProjectInfo_String");
        outAPIs.GetProjectPathEx = (void(*)(void*, char*, int))apiFunc("GetProjectPathEx");
        outAPIs.ResolveRenderPattern = (int(*)(void*, const char*, const char*, char*, int))
            apiFunc("ResolveRenderPattern");
        outAPIs.GetMediaItemTake_Source = (void*(*)(void*))apiFunc("GetMediaItemTake_Source");
        outAPIs.GetMediaSourceFileName = (void(*)(void*, char*, int))
            apiFunc("GetMediaSourceFileName");
        outAPIs.GetMediaFileMetadata = (int(*)(void*, const char*, char*, int))
            apiFunc("GetMediaFileMetadata");
        outAPIs.PCM_Sink_Enum = (unsigned int(*)(int, const char**))apiFunc("PCM_Sink_Enum");
        outAPIs.PCM_Sink_GetExtension = (const char*(*)(const char*, int))
            apiFunc("PCM_Sink_GetExtension");
        outAPIs.GetSet_LoopTimeRange2 = (void(*)(void*, bool, bool, double*, double*, bool))
            apiFunc("GetSet_LoopTimeRange2");
        outAPIs.CountProjectMarkers = (int(*)(void*, int*, int*))apiFunc("CountProjectMarkers");
        outAPIs.AddProjectMarker2 = (int(*)(void*, bool, double, double, const char*, int, int))
            apiFunc("AddProjectMarker2");
        outAPIs.GetRegionOrMarker = (void*(*)(void*, int, const char*))
            apiFunc("GetRegionOrMarker");
        outAPIs.GetSetRegionOrMarkerInfo_String =
            (bool(*)(void*, void*, const char*, char*, bool))
            apiFunc("GetSetRegionOrMarkerInfo_String");
        outAPIs.EnumProjectMarkers3 = (int(*)(void*, int, bool*, double*, double*,
                                              const char**, int*, int*))
            apiFunc("EnumProjectMarkers3");

        outAPIs.Undo_OnStateChange = (void(*)(const char*))apiFunc("Undo_OnStateChange");

        // Project state
        outAPIs.MarkProjectDirty = (void(*)(void*))apiFunc("MarkProjectDirty");

        return outAPIs.isLoaded();
    }

    // Execute a query with automatic locking, initialization check, and project fetching
    // Pattern: lock -> check initialized -> get project -> call query -> return result
    // Template parameters:
    //   Callable: any callable that takes void* project and returns Result
    //   Result: the return type of the query callable
    // apiFunc is by const reference: ppqToTime routes through here once per note and three times
    // per sustain, every frame, per highway, so a std::function copy per call is not free.
    template<typename Callable, typename Result>
    static Result performQuery(
        const std::function<void*(const char*)>& apiFunc,
        bool isInitialized,
        juce::CriticalSection& lock,
        Callable&& query,
        Result fallback)
    {
        if (!isInitialized || !apiFunc)
            return fallback;

        juce::ScopedLock scopedLock(lock);
        try
        {
            void* project = getProject(apiFunc);
            if (!project)
                return fallback;

            return query(project);
        }
        catch (...)
        {
            return fallback;
        }
    }
};
