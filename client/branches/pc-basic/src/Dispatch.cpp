// Funciones públicas de las capas de dibujo: despachan al backend activo.
#include "Api.h"
#include "GfxDevice.h"


#define MU_BACKEND_DISPATCH(ret, name, params, args) \
    ret name params { return GL::name args; }

namespace GfxDevice { MU_GFX_DEVICE_API(MU_BACKEND_DISPATCH) }
namespace BufferedDraw::Backend { using namespace BufferedDraw; MU_BUFFERED_DRAW_API(MU_BACKEND_DISPATCH) }
namespace MeshDraw { MU_MESH_DRAW_API(MU_BACKEND_DISPATCH) }
namespace Skinning { MU_SKINNING_API(MU_BACKEND_DISPATCH) }
