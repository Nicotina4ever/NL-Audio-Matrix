/*++

Copyright (c) Microsoft Corporation All Rights Reserved

Module Name:

    minipairs.h

Abstract:

    Local audio endpoint filter definitions. 

--*/

#ifndef _SYSVAD_MINIPAIRS_H_
#define _SYSVAD_MINIPAIRS_H_

#include "speakertopo.h"
#include "speakertoptable.h"
#include "speakerwavtable.h"

#include "speakerhptopo.h"
#include "speakerhptoptable.h"
#include "speakerhpwavtable.h"

#include "hdmitopo.h"
#include "hdmitoptable.h"
#include "hdmiwavtable.h"

#include "spdiftopo.h"
#include "spdiftoptable.h"
#include "spdifwavtable.h"

#include "micintopo.h"
#include "micintoptable.h"
#include "micinwavtable.h"

#include "micarraytopo.h"
#include "micarray1toptable.h"
#include "micarray2toptable.h"
#include "micarray3toptable.h"
#include "micarraywavtable.h"
#include "micarray2wavtable.h"
#include "micarray3wavtable.h"

//=============================================================================
// NL extra endpoint topology descriptors (unique pin-name GUIDs for names).
//=============================================================================
DEFINE_GUID(RETURN5_CUSTOM_NAME, 0x730A7BD9, 0xF941, 0x4092, 0xAC, 0x20, 0x2B, 0x2A, 0x7A, 0x6C, 0x85, 0x09);
DEFINE_GUID(RETURN6_CUSTOM_NAME, 0xC49E52A3, 0xA6F1, 0x4221, 0x86, 0x3F, 0x98, 0xB2, 0x39, 0xB7, 0x7F, 0x11);
DEFINE_GUID(RETURN7_CUSTOM_NAME, 0xF854D420, 0x5C60, 0x4D5C, 0x8B, 0x3C, 0x2D, 0x2C, 0x55, 0xA7, 0xE2, 0x66);
DEFINE_GUID(RETURN8_CUSTOM_NAME, 0x08FDD54B, 0x442F, 0x484C, 0xA9, 0x7F, 0x1E, 0x4D, 0x8D, 0xE8, 0x6E, 0xA8);
DEFINE_GUID(MIC5_CUSTOM_NAME, 0xDEC2081F, 0xBEBC, 0x4C13, 0xBE, 0x87, 0x2D, 0x02, 0x36, 0xAB, 0x2B, 0x70);
DEFINE_GUID(MIC6_CUSTOM_NAME, 0xA631F45A, 0x1A4E, 0x4246, 0xB8, 0x29, 0xE1, 0x4A, 0x0D, 0x0C, 0x81, 0x73);
DEFINE_GUID(MIC7_CUSTOM_NAME, 0xE8CBE566, 0xE557, 0x423B, 0x81, 0xC0, 0x5D, 0x3B, 0x98, 0xED, 0x8B, 0x88);
DEFINE_GUID(MIC8_CUSTOM_NAME, 0x54F0FA82, 0x8B88, 0x4966, 0x8E, 0xCF, 0x6C, 0xE9, 0xC5, 0x29, 0x0D, 0x82);

static
PCPIN_DESCRIPTOR Return5TopoMiniportPins[] =
{
  // KSPIN_TOPO_WAVEOUT_SOURCE
  {
    0,
    0,
    0,                                                  // InstanceCount
    NULL,                                               // AutomationTable
    {                                                   // KsPinDescriptor
      0,                                                // InterfacesCount
      NULL,                                             // Interfaces
      0,                                                // MediumsCount
      NULL,                                             // Mediums
      SIZEOF_ARRAY(SpeakerTopoPinDataRangePointersBridge),// DataRangesCount
      SpeakerTopoPinDataRangePointersBridge,            // DataRanges
      KSPIN_DATAFLOW_IN,                                // DataFlow
      KSPIN_COMMUNICATION_NONE,                         // Communication
      &KSCATEGORY_AUDIO,                                // Category
      &RETURN5_CUSTOM_NAME,                             // Name
      0                                                 // Reserved
    }
  },
  // KSPIN_TOPO_LINEOUT_DEST
  {
    0,
    0,
    0,                                                  // InstanceCount
    NULL,                                               // AutomationTable
    {                                                   // KsPinDescriptor
      0,                                                // InterfacesCount
      NULL,                                             // Interfaces
      0,                                                // MediumsCount
      NULL,                                             // Mediums
      SIZEOF_ARRAY(SpeakerTopoPinDataRangePointersBridge),// DataRangesCount
      SpeakerTopoPinDataRangePointersBridge,            // DataRanges
      KSPIN_DATAFLOW_OUT,                               // DataFlow
      KSPIN_COMMUNICATION_NONE,                         // Communication
      &KSNODETYPE_LINE_CONNECTOR,                       // Category
      &RETURN5_CUSTOM_NAME,                             // Name
      0                                                 // Reserved
    }
  }
};

static
PCFILTER_DESCRIPTOR Return5TopoMiniportFilterDescriptor =
{
  0,                                            // Version
  &AutomationSpeakerTopoFilter,                 // AutomationTable
  sizeof(PCPIN_DESCRIPTOR),                     // PinSize
  SIZEOF_ARRAY(Return5TopoMiniportPins),        // PinCount
  Return5TopoMiniportPins,                      // Pins
  sizeof(PCNODE_DESCRIPTOR),                    // NodeSize
  0,                                            // NodeCount
  NULL,                                         // Nodes
  SIZEOF_ARRAY(SpeakerTopoMiniportConnections), // ConnectionCount
  SpeakerTopoMiniportConnections,               // Connections
  0,                                            // CategoryCount
  NULL                                          // Categories
};

static
PCPIN_DESCRIPTOR Return6TopoMiniportPins[] =
{
  // KSPIN_TOPO_WAVEOUT_SOURCE
  {
    0,
    0,
    0,                                                  // InstanceCount
    NULL,                                               // AutomationTable
    {                                                   // KsPinDescriptor
      0,                                                // InterfacesCount
      NULL,                                             // Interfaces
      0,                                                // MediumsCount
      NULL,                                             // Mediums
      SIZEOF_ARRAY(SpeakerTopoPinDataRangePointersBridge),// DataRangesCount
      SpeakerTopoPinDataRangePointersBridge,            // DataRanges
      KSPIN_DATAFLOW_IN,                                // DataFlow
      KSPIN_COMMUNICATION_NONE,                         // Communication
      &KSCATEGORY_AUDIO,                                // Category
      &RETURN6_CUSTOM_NAME,                             // Name
      0                                                 // Reserved
    }
  },
  // KSPIN_TOPO_LINEOUT_DEST
  {
    0,
    0,
    0,                                                  // InstanceCount
    NULL,                                               // AutomationTable
    {                                                   // KsPinDescriptor
      0,                                                // InterfacesCount
      NULL,                                             // Interfaces
      0,                                                // MediumsCount
      NULL,                                             // Mediums
      SIZEOF_ARRAY(SpeakerTopoPinDataRangePointersBridge),// DataRangesCount
      SpeakerTopoPinDataRangePointersBridge,            // DataRanges
      KSPIN_DATAFLOW_OUT,                               // DataFlow
      KSPIN_COMMUNICATION_NONE,                         // Communication
      &KSNODETYPE_LINE_CONNECTOR,                       // Category
      &RETURN6_CUSTOM_NAME,                             // Name
      0                                                 // Reserved
    }
  }
};

static
PCFILTER_DESCRIPTOR Return6TopoMiniportFilterDescriptor =
{
  0,                                            // Version
  &AutomationSpeakerTopoFilter,                 // AutomationTable
  sizeof(PCPIN_DESCRIPTOR),                     // PinSize
  SIZEOF_ARRAY(Return6TopoMiniportPins),        // PinCount
  Return6TopoMiniportPins,                      // Pins
  sizeof(PCNODE_DESCRIPTOR),                    // NodeSize
  0,                                            // NodeCount
  NULL,                                         // Nodes
  SIZEOF_ARRAY(SpeakerTopoMiniportConnections), // ConnectionCount
  SpeakerTopoMiniportConnections,               // Connections
  0,                                            // CategoryCount
  NULL                                          // Categories
};

static
PCPIN_DESCRIPTOR Return7TopoMiniportPins[] =
{
  // KSPIN_TOPO_WAVEOUT_SOURCE
  {
    0,
    0,
    0,                                                  // InstanceCount
    NULL,                                               // AutomationTable
    {                                                   // KsPinDescriptor
      0,                                                // InterfacesCount
      NULL,                                             // Interfaces
      0,                                                // MediumsCount
      NULL,                                             // Mediums
      SIZEOF_ARRAY(SpeakerTopoPinDataRangePointersBridge),// DataRangesCount
      SpeakerTopoPinDataRangePointersBridge,            // DataRanges
      KSPIN_DATAFLOW_IN,                                // DataFlow
      KSPIN_COMMUNICATION_NONE,                         // Communication
      &KSCATEGORY_AUDIO,                                // Category
      &RETURN7_CUSTOM_NAME,                             // Name
      0                                                 // Reserved
    }
  },
  // KSPIN_TOPO_LINEOUT_DEST
  {
    0,
    0,
    0,                                                  // InstanceCount
    NULL,                                               // AutomationTable
    {                                                   // KsPinDescriptor
      0,                                                // InterfacesCount
      NULL,                                             // Interfaces
      0,                                                // MediumsCount
      NULL,                                             // Mediums
      SIZEOF_ARRAY(SpeakerTopoPinDataRangePointersBridge),// DataRangesCount
      SpeakerTopoPinDataRangePointersBridge,            // DataRanges
      KSPIN_DATAFLOW_OUT,                               // DataFlow
      KSPIN_COMMUNICATION_NONE,                         // Communication
      &KSNODETYPE_LINE_CONNECTOR,                       // Category
      &RETURN7_CUSTOM_NAME,                             // Name
      0                                                 // Reserved
    }
  }
};

static
PCFILTER_DESCRIPTOR Return7TopoMiniportFilterDescriptor =
{
  0,                                            // Version
  &AutomationSpeakerTopoFilter,                 // AutomationTable
  sizeof(PCPIN_DESCRIPTOR),                     // PinSize
  SIZEOF_ARRAY(Return7TopoMiniportPins),        // PinCount
  Return7TopoMiniportPins,                      // Pins
  sizeof(PCNODE_DESCRIPTOR),                    // NodeSize
  0,                                            // NodeCount
  NULL,                                         // Nodes
  SIZEOF_ARRAY(SpeakerTopoMiniportConnections), // ConnectionCount
  SpeakerTopoMiniportConnections,               // Connections
  0,                                            // CategoryCount
  NULL                                          // Categories
};

static
PCPIN_DESCRIPTOR Return8TopoMiniportPins[] =
{
  // KSPIN_TOPO_WAVEOUT_SOURCE
  {
    0,
    0,
    0,                                                  // InstanceCount
    NULL,                                               // AutomationTable
    {                                                   // KsPinDescriptor
      0,                                                // InterfacesCount
      NULL,                                             // Interfaces
      0,                                                // MediumsCount
      NULL,                                             // Mediums
      SIZEOF_ARRAY(SpeakerTopoPinDataRangePointersBridge),// DataRangesCount
      SpeakerTopoPinDataRangePointersBridge,            // DataRanges
      KSPIN_DATAFLOW_IN,                                // DataFlow
      KSPIN_COMMUNICATION_NONE,                         // Communication
      &KSCATEGORY_AUDIO,                                // Category
      &RETURN8_CUSTOM_NAME,                             // Name
      0                                                 // Reserved
    }
  },
  // KSPIN_TOPO_LINEOUT_DEST
  {
    0,
    0,
    0,                                                  // InstanceCount
    NULL,                                               // AutomationTable
    {                                                   // KsPinDescriptor
      0,                                                // InterfacesCount
      NULL,                                             // Interfaces
      0,                                                // MediumsCount
      NULL,                                             // Mediums
      SIZEOF_ARRAY(SpeakerTopoPinDataRangePointersBridge),// DataRangesCount
      SpeakerTopoPinDataRangePointersBridge,            // DataRanges
      KSPIN_DATAFLOW_OUT,                               // DataFlow
      KSPIN_COMMUNICATION_NONE,                         // Communication
      &KSNODETYPE_LINE_CONNECTOR,                       // Category
      &RETURN8_CUSTOM_NAME,                             // Name
      0                                                 // Reserved
    }
  }
};

static
PCFILTER_DESCRIPTOR Return8TopoMiniportFilterDescriptor =
{
  0,                                            // Version
  &AutomationSpeakerTopoFilter,                 // AutomationTable
  sizeof(PCPIN_DESCRIPTOR),                     // PinSize
  SIZEOF_ARRAY(Return8TopoMiniportPins),        // PinCount
  Return8TopoMiniportPins,                      // Pins
  sizeof(PCNODE_DESCRIPTOR),                    // NodeSize
  0,                                            // NodeCount
  NULL,                                         // Nodes
  SIZEOF_ARRAY(SpeakerTopoMiniportConnections), // ConnectionCount
  SpeakerTopoMiniportConnections,               // Connections
  0,                                            // CategoryCount
  NULL                                          // Categories
};

static
PCPIN_DESCRIPTOR Mic5TopoMiniportPins[] =
{
  // KSPIN_TOPO_MIC_ELEMENTS
  {
    0,
    0,
    0,                                              // InstanceCount
    NULL,                                           // AutomationTable
    {                                               // KsPinDescriptor
      0,                                            // InterfacesCount
      NULL,                                         // Interfaces
      0,                                            // MediumsCount
      NULL,                                         // Mediums
      SIZEOF_ARRAY(MicArray3TopoPinDataRangePointersBridge),     // DataRangesCount
      MicArray3TopoPinDataRangePointersBridge,                   // DataRanges
      KSPIN_DATAFLOW_IN,                            // DataFlow
      KSPIN_COMMUNICATION_NONE,                     // Communication
      &KSNODETYPE_MICROPHONE_ARRAY,                 // Category
      &MIC5_CUSTOM_NAME,                       // Name
      0                                             // Reserved
    }
  },

  // KSPIN_TOPO_BRIDGE
  {
    0,
    0,
    0,                                              // InstanceCount
    NULL,                                           // AutomationTable
    {                                               // KsPinDescriptor
      0,                                            // InterfacesCount
      NULL,                                         // Interfaces
      0,                                            // MediumsCount
      NULL,                                         // Mediums
      SIZEOF_ARRAY(MicArray3TopoPinDataRangePointersBridge),     // DataRangesCount
      MicArray3TopoPinDataRangePointersBridge,                   // DataRanges
      KSPIN_DATAFLOW_OUT,                           // DataFlow
      KSPIN_COMMUNICATION_NONE,                     // Communication
      &KSCATEGORY_AUDIO,                            // Category
      NULL,                                         // Name
      0                                             // Reserved
    }
  }
};

static
PCFILTER_DESCRIPTOR Mic5TopoMiniportFilterDescriptor =
{
  0,                                            // Version
  &AutomationMicArray3TopoFilter,               // AutomationTable
  sizeof(PCPIN_DESCRIPTOR),                     // PinSize
  SIZEOF_ARRAY(Mic5TopoMiniportPins),      // PinCount
  Mic5TopoMiniportPins,                    // Pins
  sizeof(PCNODE_DESCRIPTOR),                    // NodeSize
  SIZEOF_ARRAY(MicArray3TopologyNodes),         // NodeCount
  MicArray3TopologyNodes,                       // Nodes
  SIZEOF_ARRAY(MicArray3TopoMiniportConnections),// ConnectionCount
  MicArray3TopoMiniportConnections,             // Connections
  0,                                            // CategoryCount
  NULL                                          // Categories
};

static
PCPIN_DESCRIPTOR Mic6TopoMiniportPins[] =
{
  // KSPIN_TOPO_MIC_ELEMENTS
  {
    0,
    0,
    0,                                              // InstanceCount
    NULL,                                           // AutomationTable
    {                                               // KsPinDescriptor
      0,                                            // InterfacesCount
      NULL,                                         // Interfaces
      0,                                            // MediumsCount
      NULL,                                         // Mediums
      SIZEOF_ARRAY(MicArray3TopoPinDataRangePointersBridge),     // DataRangesCount
      MicArray3TopoPinDataRangePointersBridge,                   // DataRanges
      KSPIN_DATAFLOW_IN,                            // DataFlow
      KSPIN_COMMUNICATION_NONE,                     // Communication
      &KSNODETYPE_MICROPHONE_ARRAY,                 // Category
      &MIC6_CUSTOM_NAME,                       // Name
      0                                             // Reserved
    }
  },

  // KSPIN_TOPO_BRIDGE
  {
    0,
    0,
    0,                                              // InstanceCount
    NULL,                                           // AutomationTable
    {                                               // KsPinDescriptor
      0,                                            // InterfacesCount
      NULL,                                         // Interfaces
      0,                                            // MediumsCount
      NULL,                                         // Mediums
      SIZEOF_ARRAY(MicArray3TopoPinDataRangePointersBridge),     // DataRangesCount
      MicArray3TopoPinDataRangePointersBridge,                   // DataRanges
      KSPIN_DATAFLOW_OUT,                           // DataFlow
      KSPIN_COMMUNICATION_NONE,                     // Communication
      &KSCATEGORY_AUDIO,                            // Category
      NULL,                                         // Name
      0                                             // Reserved
    }
  }
};

static
PCFILTER_DESCRIPTOR Mic6TopoMiniportFilterDescriptor =
{
  0,                                            // Version
  &AutomationMicArray3TopoFilter,               // AutomationTable
  sizeof(PCPIN_DESCRIPTOR),                     // PinSize
  SIZEOF_ARRAY(Mic6TopoMiniportPins),      // PinCount
  Mic6TopoMiniportPins,                    // Pins
  sizeof(PCNODE_DESCRIPTOR),                    // NodeSize
  SIZEOF_ARRAY(MicArray3TopologyNodes),         // NodeCount
  MicArray3TopologyNodes,                       // Nodes
  SIZEOF_ARRAY(MicArray3TopoMiniportConnections),// ConnectionCount
  MicArray3TopoMiniportConnections,             // Connections
  0,                                            // CategoryCount
  NULL                                          // Categories
};

static
PCPIN_DESCRIPTOR Mic7TopoMiniportPins[] =
{
  // KSPIN_TOPO_MIC_ELEMENTS
  {
    0,
    0,
    0,                                              // InstanceCount
    NULL,                                           // AutomationTable
    {                                               // KsPinDescriptor
      0,                                            // InterfacesCount
      NULL,                                         // Interfaces
      0,                                            // MediumsCount
      NULL,                                         // Mediums
      SIZEOF_ARRAY(MicArray3TopoPinDataRangePointersBridge),     // DataRangesCount
      MicArray3TopoPinDataRangePointersBridge,                   // DataRanges
      KSPIN_DATAFLOW_IN,                            // DataFlow
      KSPIN_COMMUNICATION_NONE,                     // Communication
      &KSNODETYPE_MICROPHONE_ARRAY,                 // Category
      &MIC7_CUSTOM_NAME,                       // Name
      0                                             // Reserved
    }
  },

  // KSPIN_TOPO_BRIDGE
  {
    0,
    0,
    0,                                              // InstanceCount
    NULL,                                           // AutomationTable
    {                                               // KsPinDescriptor
      0,                                            // InterfacesCount
      NULL,                                         // Interfaces
      0,                                            // MediumsCount
      NULL,                                         // Mediums
      SIZEOF_ARRAY(MicArray3TopoPinDataRangePointersBridge),     // DataRangesCount
      MicArray3TopoPinDataRangePointersBridge,                   // DataRanges
      KSPIN_DATAFLOW_OUT,                           // DataFlow
      KSPIN_COMMUNICATION_NONE,                     // Communication
      &KSCATEGORY_AUDIO,                            // Category
      NULL,                                         // Name
      0                                             // Reserved
    }
  }
};

static
PCFILTER_DESCRIPTOR Mic7TopoMiniportFilterDescriptor =
{
  0,                                            // Version
  &AutomationMicArray3TopoFilter,               // AutomationTable
  sizeof(PCPIN_DESCRIPTOR),                     // PinSize
  SIZEOF_ARRAY(Mic7TopoMiniportPins),      // PinCount
  Mic7TopoMiniportPins,                    // Pins
  sizeof(PCNODE_DESCRIPTOR),                    // NodeSize
  SIZEOF_ARRAY(MicArray3TopologyNodes),         // NodeCount
  MicArray3TopologyNodes,                       // Nodes
  SIZEOF_ARRAY(MicArray3TopoMiniportConnections),// ConnectionCount
  MicArray3TopoMiniportConnections,             // Connections
  0,                                            // CategoryCount
  NULL                                          // Categories
};

static
PCPIN_DESCRIPTOR Mic8TopoMiniportPins[] =
{
  // KSPIN_TOPO_MIC_ELEMENTS
  {
    0,
    0,
    0,                                              // InstanceCount
    NULL,                                           // AutomationTable
    {                                               // KsPinDescriptor
      0,                                            // InterfacesCount
      NULL,                                         // Interfaces
      0,                                            // MediumsCount
      NULL,                                         // Mediums
      SIZEOF_ARRAY(MicArray3TopoPinDataRangePointersBridge),     // DataRangesCount
      MicArray3TopoPinDataRangePointersBridge,                   // DataRanges
      KSPIN_DATAFLOW_IN,                            // DataFlow
      KSPIN_COMMUNICATION_NONE,                     // Communication
      &KSNODETYPE_MICROPHONE_ARRAY,                 // Category
      &MIC8_CUSTOM_NAME,                       // Name
      0                                             // Reserved
    }
  },

  // KSPIN_TOPO_BRIDGE
  {
    0,
    0,
    0,                                              // InstanceCount
    NULL,                                           // AutomationTable
    {                                               // KsPinDescriptor
      0,                                            // InterfacesCount
      NULL,                                         // Interfaces
      0,                                            // MediumsCount
      NULL,                                         // Mediums
      SIZEOF_ARRAY(MicArray3TopoPinDataRangePointersBridge),     // DataRangesCount
      MicArray3TopoPinDataRangePointersBridge,                   // DataRanges
      KSPIN_DATAFLOW_OUT,                           // DataFlow
      KSPIN_COMMUNICATION_NONE,                     // Communication
      &KSCATEGORY_AUDIO,                            // Category
      NULL,                                         // Name
      0                                             // Reserved
    }
  }
};

static
PCFILTER_DESCRIPTOR Mic8TopoMiniportFilterDescriptor =
{
  0,                                            // Version
  &AutomationMicArray3TopoFilter,               // AutomationTable
  sizeof(PCPIN_DESCRIPTOR),                     // PinSize
  SIZEOF_ARRAY(Mic8TopoMiniportPins),      // PinCount
  Mic8TopoMiniportPins,                    // Pins
  sizeof(PCNODE_DESCRIPTOR),                    // NodeSize
  SIZEOF_ARRAY(MicArray3TopologyNodes),         // NodeCount
  MicArray3TopologyNodes,                       // Nodes
  SIZEOF_ARRAY(MicArray3TopoMiniportConnections),// ConnectionCount
  MicArray3TopoMiniportConnections,             // Connections
  0,                                            // CategoryCount
  NULL                                          // Categories
};

NTSTATUS
CreateMiniportWaveRTSYSVAD
( 
    _Out_       PUNKNOWN *,
    _In_        REFCLSID,
    _In_opt_    PUNKNOWN,
    _In_        POOL_FLAGS,
    _In_        PUNKNOWN,
    _In_opt_    PVOID,
    _In_        PENDPOINT_MINIPAIR
);

NTSTATUS
CreateMiniportTopologySYSVAD
( 
    _Out_       PUNKNOWN *,
    _In_        REFCLSID,
    _In_opt_    PUNKNOWN,
    _In_        POOL_FLAGS,
    _In_        PUNKNOWN,
    _In_opt_    PVOID,
    _In_        PENDPOINT_MINIPAIR
);

//
// Describe buffer size constraints for WaveRT buffers
//
static struct
{
    KSAUDIO_PACKETSIZE_CONSTRAINTS2 TransportPacketConstraints;
    KSAUDIO_PACKETSIZE_PROCESSINGMODE_CONSTRAINT AdditionalProcessingConstraints[1];
} SysvadWaveRtPacketSizeConstraintsRender =
{
    {
        2 * HNSTIME_PER_MILLISECOND,                // 2 ms minimum processing interval
        FILE_BYTE_ALIGNMENT,                        // 1 byte packet size alignment
        0,                                          // no maximum packet size constraint
        2,                                          // 2 processing constraints follow
        {
            STATIC_AUDIO_SIGNALPROCESSINGMODE_DEFAULT,          // constraint for default processing mode
            128,                                                // 128 samples per processing frame
            0,                                                  // NA hns per processing frame
        },
    },
    {
        {
            STATIC_AUDIO_SIGNALPROCESSINGMODE_MOVIE,            // constraint for movie processing mode
            1024,                                               // 1024 samples per processing frame
            0,                                                  // NA hns per processing frame
        },
    }
};

const SYSVAD_DEVPROPERTY SysvadWaveFilterInterfacePropertiesRender[] =
{
    {
        &DEVPKEY_KsAudio_PacketSize_Constraints2,           // Key
        DEVPROP_TYPE_BINARY,                                // Type
        sizeof(SysvadWaveRtPacketSizeConstraintsRender),    // BufferSize
        &SysvadWaveRtPacketSizeConstraintsRender,           // Buffer
    },
};

static struct
{
    KSAUDIO_PACKETSIZE_CONSTRAINTS2 TransportPacketConstraints;
} SysvadWaveRtPacketSizeConstraintsCapture =
{
    {
        2 * HNSTIME_PER_MILLISECOND,                            // 2 ms minimum processing interval
        FILE_BYTE_ALIGNMENT,                                    // 1 byte packet size alignment
        0x100000,                                               // 1 MB maximum packet size
        1,                                                      // 1 processing constraint follows
        {
            STATIC_AUDIO_SIGNALPROCESSINGMODE_COMMUNICATIONS,   // constraint for communications processing mode
            0,                                                  // NA samples per processing frame
            20 * HNSTIME_PER_MILLISECOND,                       // 200000 hns (20ms) per processing frame
        },
    },
};

const SYSVAD_DEVPROPERTY SysvadWaveFilterInterfacePropertiesCapture[] =
{
    {
        &DEVPKEY_KsAudio_PacketSize_Constraints2,           // Key
        DEVPROP_TYPE_BINARY,                                // Type
        sizeof(SysvadWaveRtPacketSizeConstraintsCapture),   // BufferSize
        &SysvadWaveRtPacketSizeConstraintsCapture,          // Buffer
    },
};

//
// Render miniports.
//

/*********************************************************************
* Topology/Wave bridge connection for speaker (internal)             *
*                                                                    *
*              +------+                +------+                      *
*              | Wave |                | Topo |                      *
*              |      |                |      |                      *
* System   --->|0    2|---> Loopback   |      |                      *
*              |      |                |      |                      *
* Offload  --->|1    3|--------------->|0    1|---> Line Out         *
*              |      |                |      |                      *
*              +------+                +------+                      *
*********************************************************************/
static
PHYSICALCONNECTIONTABLE SpeakerTopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_WAVEOUT_SOURCE,  // TopologyIn
        KSPIN_WAVE_RENDER_SOURCE,   // WaveOut
        CONNECTIONTYPE_WAVE_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR SpeakerMiniports =
{
    eSpeakerDevice,
    L"TopologySpeakerA4",                                   // make sure this or the template name matches with KSNAME_TopologySpeaker in the inf's [Strings] section 
    NULL,                                                   // optional template name
    CreateMiniportTopologySYSVAD,
    &SpeakerTopoMiniportFilterDescriptor,
    0, NULL,                                                // Interface properties
    L"WaveSpeakerA4",                                       // make sure this or the template name matches with KSNAME_WaveSpeaker in the inf's [Strings] section
    NULL,                                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &SpeakerWaveMiniportFilterDescriptor,
    ARRAYSIZE(SysvadWaveFilterInterfacePropertiesRender),   // Interface properties
    SysvadWaveFilterInterfacePropertiesRender,
    SPEAKER_DEVICE_MAX_CHANNELS,
    SpeakerPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(SpeakerPinDeviceFormatsAndModes),
    SpeakerTopologyPhysicalConnections,
    SIZEOF_ARRAY(SpeakerTopologyPhysicalConnections),
    ENDPOINT_OFFLOAD_SUPPORTED | ENDPOINT_LOOPBACK_SUPPORTED,
    SpeakerModulesWaveFilter, 
    SIZEOF_ARRAY(SpeakerModulesWaveFilter),
    &SpeakerModuleNotificationDeviceId,
    0,
};

static
ENDPOINT_MINIPAIR Return5Miniports =
{
    eSpeakerDevice,
    L"TopologyReturn5N",
    NULL,
    CreateMiniportTopologySYSVAD,
    &Return5TopoMiniportFilterDescriptor,
    0, NULL,
    L"WaveReturn5N",
    NULL,
    CreateMiniportWaveRTSYSVAD,
    &SpeakerWaveMiniportFilterDescriptor,
    ARRAYSIZE(SysvadWaveFilterInterfacePropertiesRender),
    SysvadWaveFilterInterfacePropertiesRender,
    SPEAKER_DEVICE_MAX_CHANNELS,
    SpeakerPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(SpeakerPinDeviceFormatsAndModes),
    SpeakerTopologyPhysicalConnections,
    SIZEOF_ARRAY(SpeakerTopologyPhysicalConnections),
    ENDPOINT_OFFLOAD_SUPPORTED | ENDPOINT_LOOPBACK_SUPPORTED,
    SpeakerModulesWaveFilter,
    SIZEOF_ARRAY(SpeakerModulesWaveFilter),
    &SpeakerModuleNotificationDeviceId,
    4,
};

static
ENDPOINT_MINIPAIR Return6Miniports =
{
    eSpeakerDevice,
    L"TopologyReturn6N",
    NULL,
    CreateMiniportTopologySYSVAD,
    &Return6TopoMiniportFilterDescriptor,
    0, NULL,
    L"WaveReturn6N",
    NULL,
    CreateMiniportWaveRTSYSVAD,
    &SpeakerWaveMiniportFilterDescriptor,
    ARRAYSIZE(SysvadWaveFilterInterfacePropertiesRender),
    SysvadWaveFilterInterfacePropertiesRender,
    SPEAKER_DEVICE_MAX_CHANNELS,
    SpeakerPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(SpeakerPinDeviceFormatsAndModes),
    SpeakerTopologyPhysicalConnections,
    SIZEOF_ARRAY(SpeakerTopologyPhysicalConnections),
    ENDPOINT_OFFLOAD_SUPPORTED | ENDPOINT_LOOPBACK_SUPPORTED,
    SpeakerModulesWaveFilter,
    SIZEOF_ARRAY(SpeakerModulesWaveFilter),
    &SpeakerModuleNotificationDeviceId,
    5,
};

static
ENDPOINT_MINIPAIR Return7Miniports =
{
    eSpeakerDevice,
    L"TopologyReturn7N",
    NULL,
    CreateMiniportTopologySYSVAD,
    &Return7TopoMiniportFilterDescriptor,
    0, NULL,
    L"WaveReturn7N",
    NULL,
    CreateMiniportWaveRTSYSVAD,
    &SpeakerWaveMiniportFilterDescriptor,
    ARRAYSIZE(SysvadWaveFilterInterfacePropertiesRender),
    SysvadWaveFilterInterfacePropertiesRender,
    SPEAKER_DEVICE_MAX_CHANNELS,
    SpeakerPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(SpeakerPinDeviceFormatsAndModes),
    SpeakerTopologyPhysicalConnections,
    SIZEOF_ARRAY(SpeakerTopologyPhysicalConnections),
    ENDPOINT_OFFLOAD_SUPPORTED | ENDPOINT_LOOPBACK_SUPPORTED,
    SpeakerModulesWaveFilter,
    SIZEOF_ARRAY(SpeakerModulesWaveFilter),
    &SpeakerModuleNotificationDeviceId,
    6,
};

static
ENDPOINT_MINIPAIR Return8Miniports =
{
    eSpeakerDevice,
    L"TopologyReturn8N",
    NULL,
    CreateMiniportTopologySYSVAD,
    &Return8TopoMiniportFilterDescriptor,
    0, NULL,
    L"WaveReturn8N",
    NULL,
    CreateMiniportWaveRTSYSVAD,
    &SpeakerWaveMiniportFilterDescriptor,
    ARRAYSIZE(SysvadWaveFilterInterfacePropertiesRender),
    SysvadWaveFilterInterfacePropertiesRender,
    SPEAKER_DEVICE_MAX_CHANNELS,
    SpeakerPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(SpeakerPinDeviceFormatsAndModes),
    SpeakerTopologyPhysicalConnections,
    SIZEOF_ARRAY(SpeakerTopologyPhysicalConnections),
    ENDPOINT_OFFLOAD_SUPPORTED | ENDPOINT_LOOPBACK_SUPPORTED,
    SpeakerModulesWaveFilter,
    SIZEOF_ARRAY(SpeakerModulesWaveFilter),
    &SpeakerModuleNotificationDeviceId,
    7,
};

/*********************************************************************
* Topology/Wave bridge connection for speaker (external:headphone)   *
*                                                                    *
*              +------+                +------+                      *
*              | Wave |                | Topo |                      *
*              |      |                |      |                      *
* System   --->|0    2|---> Loopback   |      |                      *
*              |      |                |      |                      *
* Offload  --->|1    3|--------------->|0    1|---> Line Out         *
*              |      |                |      |                      *
*              +------+                +------+                      *
*********************************************************************/
static
PHYSICALCONNECTIONTABLE SpeakerHpTopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_WAVEOUT_SOURCE,  // TopologyIn
        KSPIN_WAVE_RENDER_SOURCE,   // WaveOut
        CONNECTIONTYPE_WAVE_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR SpeakerHpMiniports =
{
    eSpeakerHpDevice,
    L"TopologySpeakerHeadphone",            // make sure this or the template name matches with KSNAME_TopologySpeakerHeadphone in the inf's [Strings] section 
    NULL,                                   // optional template name
    CreateMiniportTopologySYSVAD,
    &SpeakerHpTopoMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    L"WaveSpeakerHeadphone",                // make sure this or the template name matches with KSNAME_WaveSpeakerHeadphone in the inf's [Strings] section
    NULL,                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &SpeakerHpWaveMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    SPEAKERHP_DEVICE_MAX_CHANNELS,
    SpeakerHpPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(SpeakerHpPinDeviceFormatsAndModes),
    SpeakerHpTopologyPhysicalConnections,
    SIZEOF_ARRAY(SpeakerHpTopologyPhysicalConnections),
    ENDPOINT_OFFLOAD_SUPPORTED | ENDPOINT_LOOPBACK_SUPPORTED,
    SpeakerHpModulesWaveFilter, 
    SIZEOF_ARRAY(SpeakerHpModulesWaveFilter),
    &SpeakerHpModuleNotificationDeviceId,
    1,
};

/*********************************************************************
* Topology/Wave bridge connection for hdmi endpoint                  *
*                                                                    *
*              +------+                +------+                      *
*              | Wave |                | Topo |                      *
*              |      |                |      |                      *
* System   --->|0    1|---> Loopback   |      |                      *
*              |      |                |      |                      *
*              |     2|--------------->|0    1|---> Line Out         *
*              |      |                |      |                      *
*              +------+                +------+                      *
*********************************************************************/
static
PHYSICALCONNECTIONTABLE HdmiTopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_WAVEOUT_SOURCE,  // TopologyIn
        KSPIN_WAVE_RENDER2_SOURCE,  // WaveOut (no offloading)
        CONNECTIONTYPE_WAVE_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR HdmiMiniports =
{
    eHdmiRenderDevice,
    L"TopologyHdmiA2",                      // make sure this or the template name matches with KSNAME_TopologyHdmi in the inf's [Strings] section 
    NULL,                                   // optional template name
    CreateHdmiMiniportTopology,
    &HdmiTopoMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    L"WaveHdmiA2",                          // make sure this or the template name matches with KSNAME_WaveHdmi in the inf's [Strings] section
    NULL,                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &HdmiWaveMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    HDMI_DEVICE_MAX_CHANNELS,
    HdmiPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(HdmiPinDeviceFormatsAndModes),
    HdmiTopologyPhysicalConnections,
    SIZEOF_ARRAY(HdmiTopologyPhysicalConnections),
    ENDPOINT_LOOPBACK_SUPPORTED,
    NULL, 0, NULL,                          // audio module settings.
    3,
};

/*********************************************************************
* Topology/Wave bridge connection for spdif (internal)               *
*                                                                    *
*              +------+                +------+                      *
*              | Wave |                | Topo |                      *
*              |      |                |      |                      *
* System   --->|0    2|---> Loopback   |      |                      *
*              |      |                |      |                      *
* Offload  --->|1    3|--------------->|0    1|---> Line Out         *
*              |      |                |      |                      *
*              +------+                +------+                      *
*********************************************************************/
static
PHYSICALCONNECTIONTABLE SpdifTopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_WAVEOUT_SOURCE,  // TopologyIn
        KSPIN_WAVE_RENDER_SOURCE,   // WaveOut
        CONNECTIONTYPE_WAVE_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR SpdifMiniports =
{
    eSpdifRenderDevice,
    L"TopologySpdif",                                       // make sure this or the template name matches with KSNAME_TopologySpeaker in the inf's [Strings] section 
    NULL,                                                   // optional template name
    CreateMiniportTopologySYSVAD,
    &SpdifTopoMiniportFilterDescriptor,
    0, NULL,                                                // Interface properties
    L"WaveSpdif",                                           // make sure this or the template name matches with KSNAME_WaveSpeaker in the inf's [Strings] section
    NULL,                                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &SpdifWaveMiniportFilterDescriptor,
    ARRAYSIZE(SysvadWaveFilterInterfacePropertiesRender),   // Interface properties
    SysvadWaveFilterInterfacePropertiesRender,
    SPDIF_DEVICE_MAX_CHANNELS,
    SpdifPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(SpdifPinDeviceFormatsAndModes),
    SpdifTopologyPhysicalConnections,
    SIZEOF_ARRAY(SpdifTopologyPhysicalConnections),
    ENDPOINT_OFFLOAD_SUPPORTED | ENDPOINT_LOOPBACK_SUPPORTED,
    NULL, 0, NULL,                                          // audio module settings.
    2,
};

//
// Capture miniports.
//

/*********************************************************************
* Topology/Wave bridge connection for mic in                         *
*                                                                    *
*              +------+    +------+                                  *
*              | Topo |    | Wave |                                  *
*              |      |    |      |                                  *
*  Mic in  --->|0    1|===>|0    1|---> Capture Host Pin             *
*              |      |    |      |                                  *
*              +------+    +------+                                  *
*********************************************************************/
static
PHYSICALCONNECTIONTABLE MicInTopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_BRIDGE,          // TopologyOut
        KSPIN_WAVE_BRIDGE,          // WaveIn
        CONNECTIONTYPE_TOPOLOGY_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR MicInMiniports =
{
    eMicInDevice,
    L"TopologyMicIn",                       // make sure this or the template name matches with KSNAME_TopologyMicIn in the inf's [Strings] section 
    NULL,                                   // optional template name
    CreateMiniportTopologySYSVAD,
    &MicInTopoMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    L"WaveMicIn",                           // make sure this or the template name matches with KSNAME_WaveMicIn in the inf's [Strings] section
    NULL,                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &MicInWaveMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    MICIN_DEVICE_MAX_CHANNELS,
    MicInPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(MicInPinDeviceFormatsAndModes),
    MicInTopologyPhysicalConnections,
    SIZEOF_ARRAY(MicInTopologyPhysicalConnections),
    ENDPOINT_NO_FLAGS,
    NULL, 0, NULL,                          // audio module settings.
    0,
};

/*********************************************************************
* Topology/Wave bridge connection for mic array  1 (front)           *
*                                                                    *
*              +------+    +------+                                  *
*              | Topo |    | Wave |                                  *
*              |      |    |      |                                  *
*  Mic in  --->|0    1|===>|0    1|---> Capture Host Pin             *
*              |      |    |      |                                  *
*              +------+    +------+                                  *
*********************************************************************/
static
PHYSICALCONNECTIONTABLE MicArray1TopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_BRIDGE,          // TopologyOut
        KSPIN_WAVE_BRIDGE,          // WaveIn
        CONNECTIONTYPE_TOPOLOGY_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR MicArray1Miniports =
{
    eMicArrayDevice1,
    L"TopologyMicArray1",                                   // make sure this or the template name matches with KSNAME_TopologyMicArray1 in the inf's [Strings] section 
    NULL,                                                   // optional template name
    CreateMicArrayMiniportTopology,
    &MicArray1TopoMiniportFilterDescriptor,
    0, NULL,                                                // Interface properties
    L"WaveMicArray1",                                       // make sure this or the template name matches with KSNAME_WaveMicArray1 in the inf's [Strings] section
    NULL,                                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &MicArrayWaveMiniportFilterDescriptor,
    ARRAYSIZE(SysvadWaveFilterInterfacePropertiesCapture),  // Interface properties
    SysvadWaveFilterInterfacePropertiesCapture,
    MICARRAY_DEVICE_MAX_CHANNELS,
    MicArrayPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(MicArrayPinDeviceFormatsAndModes),
    MicArray1TopologyPhysicalConnections,
    SIZEOF_ARRAY(MicArray1TopologyPhysicalConnections),
    ENDPOINT_SOUNDDETECTOR_SUPPORTED,
    NULL, 0, NULL,                          // audio module settings.
    1,
};

/*********************************************************************
* Topology/Wave bridge connection for mic array  2 (back)            *
*                                                                    *
*              +------+    +------+                                  *
*              | Topo |    | Wave |                                  *
*              |      |    |      |                                  *
*  Mic in  --->|0    1|===>|0    1|---> Capture Host Pin             *
*              |      |    |      |                                  *
*              +------+    +------+                                  *
*********************************************************************/
static
PHYSICALCONNECTIONTABLE MicArray2TopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_BRIDGE,          // TopologyOut
        KSPIN_WAVE_BRIDGE,          // WaveIn
        CONNECTIONTYPE_TOPOLOGY_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR MicArray2Miniports =
{
    eMicArrayDevice2,
    L"TopologyMicArray2",                   // make sure this or the template name matches with KSNAME_TopologyMicArray2 in the inf's [Strings] section 
    NULL,                                   // optional template name
    CreateMicArrayMiniportTopology,
    &MicArray2TopoMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    L"WaveMicArray2",                       // make sure this or the template name matches with KSNAME_WaveMicArray2 in the inf's [Strings] section
    NULL,                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &MicArray2WaveMiniportFilterDescriptor,
    ARRAYSIZE(SysvadWaveFilterInterfacePropertiesCapture),  // Interface properties
    SysvadWaveFilterInterfacePropertiesCapture,
    MICARRAY2_DEVICE_MAX_CHANNELS,
    MicArray2PinDeviceFormatsAndModes,
    SIZEOF_ARRAY(MicArray2PinDeviceFormatsAndModes),
    MicArray2TopologyPhysicalConnections,
    SIZEOF_ARRAY(MicArray2TopologyPhysicalConnections),
    ENDPOINT_SOUNDDETECTOR_SUPPORTED,
    NULL, 0, NULL,                          // audio module settings.
    2,
};

/*********************************************************************
* Topology/Wave bridge connection for mic array  3 (combined)        *
*                                                                    *
*              +------+    +------+                                  *
*              | Topo |    | Wave |                                  *
*              |      |    |      |                                  *
*  Mic in  --->|0    1|===>|0    1|---> Capture Host Pin             *
*              |      |    |      |                                  *
*              +------+    +------+                                  *
*********************************************************************/
static
PHYSICALCONNECTIONTABLE MicArray3TopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_BRIDGE,          // TopologyOut
        KSPIN_WAVE_BRIDGE,          // WaveIn
        CONNECTIONTYPE_TOPOLOGY_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR MicArray3Miniports =
{
    eMicArrayDevice3,
    L"TopologyMicArray3",                   // make sure this or the template name matches with KSNAME_TopologyMicArray3 in the inf's [Strings] section 
    NULL,                                   // optional template name
    CreateMicArrayMiniportTopology,
    &MicArray3TopoMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    L"WaveMicArray3",                       // make sure this or the template name matches with KSNAME_WaveMicArray3 in the inf's [Strings] section
    NULL,                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &MicArray3WaveMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    MICARRAY3_DEVICE_MAX_CHANNELS,
    MicArray3PinDeviceFormatsAndModes,
    SIZEOF_ARRAY(MicArray3PinDeviceFormatsAndModes),
    MicArray3TopologyPhysicalConnections,
    SIZEOF_ARRAY(MicArray3TopologyPhysicalConnections),
    ENDPOINT_NO_FLAGS,
    NULL, 0, NULL,                          // audio module settings.
    3,
};

static
ENDPOINT_MINIPAIR Mic5Miniports =
{
    eMicArrayDevice3,
    L"TopologyMic5N",
    NULL,
    CreateMicArrayMiniportTopology,
    &Mic5TopoMiniportFilterDescriptor,
    0, NULL,
    L"WaveMic5N",
    NULL,
    CreateMiniportWaveRTSYSVAD,
    &MicArray3WaveMiniportFilterDescriptor,
    0, NULL,
    MICARRAY3_DEVICE_MAX_CHANNELS,
    MicArray3PinDeviceFormatsAndModes,
    SIZEOF_ARRAY(MicArray3PinDeviceFormatsAndModes),
    MicArray3TopologyPhysicalConnections,
    SIZEOF_ARRAY(MicArray3TopologyPhysicalConnections),
    ENDPOINT_NO_FLAGS,
    NULL, 0, NULL,
    4,
};

static
ENDPOINT_MINIPAIR Mic6Miniports =
{
    eMicArrayDevice3,
    L"TopologyMic6N",
    NULL,
    CreateMicArrayMiniportTopology,
    &Mic6TopoMiniportFilterDescriptor,
    0, NULL,
    L"WaveMic6N",
    NULL,
    CreateMiniportWaveRTSYSVAD,
    &MicArray3WaveMiniportFilterDescriptor,
    0, NULL,
    MICARRAY3_DEVICE_MAX_CHANNELS,
    MicArray3PinDeviceFormatsAndModes,
    SIZEOF_ARRAY(MicArray3PinDeviceFormatsAndModes),
    MicArray3TopologyPhysicalConnections,
    SIZEOF_ARRAY(MicArray3TopologyPhysicalConnections),
    ENDPOINT_NO_FLAGS,
    NULL, 0, NULL,
    5,
};

static
ENDPOINT_MINIPAIR Mic7Miniports =
{
    eMicArrayDevice3,
    L"TopologyMic7N",
    NULL,
    CreateMicArrayMiniportTopology,
    &Mic7TopoMiniportFilterDescriptor,
    0, NULL,
    L"WaveMic7N",
    NULL,
    CreateMiniportWaveRTSYSVAD,
    &MicArray3WaveMiniportFilterDescriptor,
    0, NULL,
    MICARRAY3_DEVICE_MAX_CHANNELS,
    MicArray3PinDeviceFormatsAndModes,
    SIZEOF_ARRAY(MicArray3PinDeviceFormatsAndModes),
    MicArray3TopologyPhysicalConnections,
    SIZEOF_ARRAY(MicArray3TopologyPhysicalConnections),
    ENDPOINT_NO_FLAGS,
    NULL, 0, NULL,
    6,
};

static
ENDPOINT_MINIPAIR Mic8Miniports =
{
    eMicArrayDevice3,
    L"TopologyMic8N",
    NULL,
    CreateMicArrayMiniportTopology,
    &Mic8TopoMiniportFilterDescriptor,
    0, NULL,
    L"WaveMic8N",
    NULL,
    CreateMiniportWaveRTSYSVAD,
    &MicArray3WaveMiniportFilterDescriptor,
    0, NULL,
    MICARRAY3_DEVICE_MAX_CHANNELS,
    MicArray3PinDeviceFormatsAndModes,
    SIZEOF_ARRAY(MicArray3PinDeviceFormatsAndModes),
    MicArray3TopologyPhysicalConnections,
    SIZEOF_ARRAY(MicArray3TopologyPhysicalConnections),
    ENDPOINT_NO_FLAGS,
    NULL, 0, NULL,
    7,
};

//=============================================================================
//
// Render miniport pairs.
//
static
PENDPOINT_MINIPAIR  g_RenderEndpoints[] = 
{
    // Four independent render/capture pairs form the virtual-device pool.
    // Pair indexes are stable and are also used by the user-mode transport.
    &SpeakerMiniports,
    &SpeakerHpMiniports,
    &SpdifMiniports,
    &HdmiMiniports,
    &Return5Miniports,
    &Return6Miniports,
    &Return7Miniports,
    &Return8Miniports,
};

#define g_cRenderEndpoints  (SIZEOF_ARRAY(g_RenderEndpoints))

//=============================================================================
//
// Capture miniport pairs.
//
static
PENDPOINT_MINIPAIR  g_CaptureEndpoints[] = 
{
    &MicInMiniports,
    &MicArray1Miniports,
    &MicArray2Miniports,
    &MicArray3Miniports,
    &Mic5Miniports,
    &Mic6Miniports,
    &Mic7Miniports,
    &Mic8Miniports,
};

#define g_cCaptureEndpoints (SIZEOF_ARRAY(g_CaptureEndpoints))

//=============================================================================
//
// Total miniports = # endpoints * 2 (topology + wave).
//
#define g_MaxMiniports  ((g_cRenderEndpoints + g_cCaptureEndpoints) * 2)

#endif // _SYSVAD_MINIPAIRS_H_

