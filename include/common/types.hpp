#pragma once

#include <cstddef>
#include <cstdint>

namespace db {
    //databases avoid jus saying plain int or plain uint bcuz the byte size of int and uint can vary accross platforms and stuff so using the default ones imported from cstdint is used
    using page_id_t = int32_t; // Unique ID of a 4KB Page on disk
    using frame_id_t = int32_t; // Slot index inside the Buffer Pool (RAM)
    using slot_id_t = uint16_t; // Record Slotindex inside a Page
    using txn_id_t = int32_t; // Transaction ID
    using lsn_t = int32_t; // Log Sequence Number (LSN) of a log record

    //Sentinel Values (representing  "null" or "not found" values)
    constexpr page_id_t INVALID_PAGE_ID = -1;
    constexpr frame_id_t INVALID_FRAME_ID = -1; 
    constexpr txn_id_t INVALID_TXN_ID = -1;
    constexpr lsn_t INVALID_LSN = -1;

    //storage engine constants
    constexpr std::size_t PAGE_SIZE = 4096; // 4KB Page Size
    
} //namespace db

