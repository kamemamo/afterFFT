// PiPL リソース。名前・マッチ名・フラグは AfterFFT.h / AfterFFT.cpp と一致させること。
#include "AEConfig.h"
#include "AE_EffectVers.h"

#ifndef AE_OS_WIN
	#include <AE_General.r>
#endif

resource 'PiPL' (16000) {
	{
		Kind {
			AEEffect
		},
		Name {
			"afterFFT Audio Bands"
		},
		Category {
			"afterFFT"
		},
#ifdef AE_OS_WIN
    #if defined(AE_PROC_INTELx64)
		CodeWin64X86 {"EffectMain"},
    #elif defined(AE_PROC_ARM64)
		CodeWinARM64 {"EffectMain"},
    #endif
#elif defined(AE_OS_MAC)
		CodeMacIntel64 {"EffectMain"},
		CodeMacARM64 {"EffectMain"},
#endif
		AE_PiPL_Version {
			2,
			0
		},
		AE_Effect_Spec_Version {
			PF_PLUG_IN_VERSION,
			PF_PLUG_IN_SUBVERS
		},
		AE_Effect_Version {
			/* PF_VERSION(0, 3, 0, PF_Stage_DEVELOP, 1) = (3<<15) + 1 */
			98305
		},
		AE_Effect_Info_Flags {
			0
		},
		AE_Effect_Global_OutFlags {
			/* DEEP_COLOR_AWARE | I_USE_AUDIO | SEND_UPDATE_PARAMS_UI */
			0x06100000
		},
		AE_Effect_Global_OutFlags_2 {
			/* SUPPORTS_THREADED_RENDERING */
			0x08000000
		},
		AE_Effect_Match_Name {
			"AFFT AudioBands"
		},
		AE_Reserved_Info {
			0
		},
		AE_Effect_Support_URL {
			"https://www.adobe.com"
		}
	}
};
