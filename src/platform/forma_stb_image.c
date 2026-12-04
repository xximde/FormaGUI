/* MinGW GCC реализует _Thread_local через emutls (__emutls_get_address из
 * libgcc_s_seh-1.dll): TLS в stb утянул бы системную DLL-зависимость в
 * FormaGUI.dll и повесил бы __emutls_get_address на потребителей статики.
 * stb используется только из рендер-потока — потококонстантность не нужна,
 * поэтому штатный opt-out stb переводит его состояние в обычные глобалы. */
#define STBI_NO_THREAD_LOCALS
/* PLAT-13: публичный контракт путей — UTF-8, а сток fopen на Windows ANSI
 * кодовой страницы (кириллические папки профилей не открывались). С этим
 * флагом stb сам делает MultiByteToWideChar + _wfopen. */
#define STBI_WINDOWS_UTF8
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>
