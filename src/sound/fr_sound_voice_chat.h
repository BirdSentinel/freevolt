//-----------------------------------------------------------------------------
// File: fr_sound_voice_chat.h
//
// Desc: Class and strucuture definitions related to VoiceCommunicator support
//
// Hist: 1.17.02 - Created
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------

#ifndef FR_SOUND_VOICE_CHAT_H
#define FR_SOUND_VOICE_CHAT_H

#include "platform/fr_platform_sdk_compat.h"
#include <xvoice.h>
#include "platform/fr_platform_online_compat.h"

class CVoiceManager;

class CVoiceCommunicator {
  public:
    friend CVoiceManager;

    CVoiceCommunicator();
    ~CVoiceCommunicator();

    HRESULT Initialize(CVoiceManager* pManager);
    HRESULT Shutdown();

    HRESULT ResetMicrophone();
    HRESULT ResetHeadphone();
    HRESULT OnInsertion(DWORD dwSlot);
    HRESULT OnRemoval();

    DWORD MicrophonePacketStatus();
    HRESULT GetMicrophonePacket(XMEDIAPACKET* pPacket);
    HRESULT SubmitMicrophonePacket(XMEDIAPACKET* pPacket);

    DWORD HeadphonePacketStatus();
    HRESULT GetHeadphonePacket(XMEDIAPACKET* pPacket);
    HRESULT SubmitHeadphonePacket(XMEDIAPACKET* pPacket);

  private:
    CVoiceManager* m_pManager;
    LONG m_lSlot;
    XMediaObject* m_pMicrophoneXMO;
    XMediaObject* m_pHeadphoneXMO;
    LPXVOICEENCODER m_pEncoderXMO;
    LPXVOICEDECODER m_pDecoderXMO;

    DWORD m_dwSRCReadPosition;
    DWORD m_dwRampTime;

    DWORD* m_adwMicrophonePacketStatus;
    DWORD m_dwNextMicrophonePacket;
    BYTE* m_pbMicrophoneBuffer;

    DWORD* m_adwHeadphonePacketStatus;
    DWORD m_dwNextHeadphonePacket;
    BYTE* m_pbHeadphoneBuffer;
};

#endif // FR_SOUND_VOICE_CHAT_H