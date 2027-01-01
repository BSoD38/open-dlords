#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::formats {

// EVENTS.DCL and EVENTS.COD: the scripts that scene triggers call by name.
struct EventScripts {
    // Room in the declaration tables; the game refuses a file that fills the last entry.
    static constexpr std::size_t max_events = 1024;
    static constexpr std::size_t max_arguments = 32;

    enum Opcode : std::uint16_t {
        End = 1,
        Stop = 2,
        Jump = 3,
        JumpIfState = 4,
        OpenDoor = 5,
        ShutDoor = 6,
        Wait = 7,
        SetState = 8,
        ToggleState = 9,
        SetSwitch = 10,
        ToggleSwitch = 11,
        EnableTrigger = 12,
        DisableTrigger = 13,
        EnableArea = 14,
        DisableArea = 15,
        EnableSwitch = 16,
        DisableSwitch = 17,
        GiveToPlayer = 23,
        SpawnCreatures = 27,
        JumpIfHasItem = 30,
        OpenDoors = 35,
        ShutDoors = 36,
        WakeCreatures = 37,
        LaunchAtProp = 38,
        ActAsPool = 39,
        ActAsFire = 40,
        ChangeProp = 41,
        ChangeSegment = 42,
        JumpIfPartyInArea = 43,
        MoveDoor = 47,
        TakeItem = 48,
        // The same as `TakeItem`.
        TakeItemToo = 49,
        JumpIfSlotFree = 50,
        JumpIfSlotHolds = 51,
        RemovePlacedItem = 53,
        RunTrigger = 55,
        MatchFlags = 58,
        MoveActor = 59,
        TurnProp = 64,
        SwapProps = 65,
        JumpIfSwitch = 67,
        PlaySound = 68,
        PlaceItem = 72,
        SpawnCreature = 76,
        LaunchFromPlace = 78,
        SwapItem = 80,
        SetQuest = 83,
        EndGame = 84,
        WalkProp = 86,
        SetUsable = 88,
        PushOut = 89,
        AddLight = 90,
        CircleProp = 91,
        SetCanBeHurt = 93,
        StartSpawner = 94,
        MoveAreaToProp = 95,
        CheckRunes = 96,
        LaunchFromProp = 97,
        MoveChessman = 98,
        AttachItem = 99,
        ResetChess = 100,
        AdvancePlace = 101,
        JoinWithBeam = 103,
        SetEncounters = 104,
        RotateDoor = 105,
        JumpIfQuest = 106,
        PushAway = 108,
        SetGameStatus = 109,
        SetPlacedItemUsable = 110,
        MoveParty = 111,
        BreakProp = 112,
        PlaySoundAtProp = 113,
    };

    struct Instruction {
        std::uint16_t opcode = 0;
        // The event waits here until the action has finished.
        bool queued = false;
        // Indices into the arguments of the trigger that runs the event.
        std::vector<std::uint16_t> arguments;
        // The instruction a jump opcode continues at when its test passes.
        std::optional<std::size_t> jump;
    };

    struct Event {
        std::string name;
        std::string description;
        // An argument whose name starts with '!' refers to a state flag or to a record of a scene table.
        std::vector<std::string> arguments;
        std::vector<Instruction> instructions;
    };

    std::vector<Event> events;

    const Event* find(std::string_view name) const;

    static bool has_jump(std::uint16_t opcode);
    static EventScripts parse(std::span<const std::byte> declarations, std::span<const std::byte> code);
};

} // namespace odl::formats
