# Local RG DS Plus patch: panfrost is render-only; give Mesa's WSI the KMS card (rockchip-drm) so VK_KHR_display sees the screens.
import sys
p = sys.argv[1] + '/src/panfrost/vulkan/panvk_wsi.c'
s = open(p).read()
if 'panvk_find_display_fd' not in s:
    helper = '''
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <xf86drmMode.h>

/* The first /dev/dri/card* with connectors (or PANVK_DISPLAY_NODE); -1 if none. */
static int
panvk_find_display_fd(void)
{
   const char *node = getenv("PANVK_DISPLAY_NODE");
   for (int i = 0; i < 8; i++) {
      char path[32];
      if (node)
         snprintf(path, sizeof(path), "%s", node);
      else
         snprintf(path, sizeof(path), "/dev/dri/card%d", i);
      int fd = open(path, O_RDWR | O_CLOEXEC);
      if (fd >= 0) {
         drmModeResPtr res = drmModeGetResources(fd);
         bool kms = res && res->count_connectors > 0;
         if (res)
            drmModeFreeResources(res);
         if (kms)
            return fd;
         close(fd);
      }
      if (node)
         break;
   }
   return -1;
}

VkResult
panvk_wsi_init('''
    s = s.replace('\nVkResult\npanvk_wsi_init(', helper, 1)
    s = s.replace('panvk_wsi_proc_addr, &instance->vk.alloc, -1,',
                  'panvk_wsi_proc_addr, &instance->vk.alloc,\n                            panvk_find_display_fd(),', 1)
    open(p, 'w').write(s)
print('patched' if 'panvk_find_display_fd()' in open(p).read() else 'FAILED')

# Local RG DS Plus patch 2: SDL_GPU skips non-conformant drivers, and PanVK reports none on Bifrost (v6/v7).
# PANVK_REPORT_CONFORMANT=1 reports 1.4.0.0 so SDL_GPU will use it (it is still the same, unofficial driver).
p = sys.argv[1] + '/src/panfrost/vulkan/panvk_vX_physical_device.c'
s = open(p).read()
a = '''   if (PAN_ARCH == 10)
      return (VkConformanceVersion){1, 4, 1, 2};
'''
if 'PANVK_REPORT_CONFORMANT' not in s:
    assert a in s
    s = s.replace(a, a + '''
   if (getenv("PANVK_REPORT_CONFORMANT"))
      return (VkConformanceVersion){1, 4, 0, 0};
''', 1)
    if '#include <stdlib.h>' not in s:
        s = '#include <stdlib.h>\n' + s
    open(p, 'w').write(s)
print('patched conformance' if 'PANVK_REPORT_CONFORMANT' in open(p).read() else 'FAILED conformance')
