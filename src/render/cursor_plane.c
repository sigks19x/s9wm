#include "s9wm/render/cursor_plane.h"
#include "s9wm/common/server.h"
#include "s9wm/manage/monitor.h"

#include <drm_fourcc.h>
#include <linux/dma-buf.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wlr/backend/drm.h>
#include <wlr/interfaces/wlr_output.h>
#include <wlr/render/allocator.h>
#include <wlr/render/drm_format_set.h>
#include <wlr/render/interface.h>
#include <wlr/render/swapchain.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/util/addon.h>
#include <stdio.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/util/log.h>

#define CURSOR_CACHE_SIZE 24

struct cursor_cache_entry {
	char name[64];
	const void *manager;
	float scale;
	enum wl_output_transform transform;
	int width, height;
	uint64_t used;
	struct wlr_buffer *buffer; /* LINEAR, owned by the cache */
};

struct cursor_plane {
	struct wlr_addon addon;
	struct wlr_swapchain *linear; /* uncached images: client surfaces, animation */
	struct cursor_cache_entry cache[CURSOR_CACHE_SIZE];
	uint64_t clock;
};

/* Name of the xcursor being set right now, if cursor_plane_set_xcursor()
 * is on the stack: wlroots calls set_cursor synchronously from it. */
static const char *pending_name;
static const void *pending_manager;

/* The DRM backend shares one impl table between its outputs; it's patched
 * once and the originals handle every output without a cursor_plane addon. */
static const struct wlr_drm_format_set *(*orig_get_cursor_formats)(
	struct wlr_output *output, uint32_t buffer_caps);
static bool (*orig_set_cursor)(struct wlr_output *output,
							   struct wlr_buffer *buffer, int hotspot_x,
							   int hotspot_y);
static struct wlr_drm_format_set render_side_formats;

/* wlr_renderer_get_render_formats() isn't exported by wlroots 0.20. */
static const struct wlr_drm_format_set *render_formats(void) {
	const struct wlr_renderer_impl *impl = server.renderer->WLR_PRIVATE.impl;
	return impl->get_render_formats ? impl->get_render_formats(server.renderer)
									: NULL;
}

static void cursor_cache_clear(struct cursor_plane *cp) {
	for (int i = 0; i < CURSOR_CACHE_SIZE; i++) {
		if (cp->cache[i].buffer)
			wlr_buffer_drop(cp->cache[i].buffer);
		cp->cache[i] = (struct cursor_cache_entry){0};
	}
}

static void cursor_plane_addon_destroy(struct wlr_addon *addon) {
	struct cursor_plane *cp = wl_container_of(addon, cp, addon);
	cursor_cache_clear(cp);
	wlr_addon_finish(&cp->addon);
	wlr_swapchain_destroy(cp->linear);
	free(cp);
}

static const struct wlr_addon_interface cursor_plane_addon_impl = {
	.name = "s9wm_cursor_plane",
	.destroy = cursor_plane_addon_destroy,
};

static struct cursor_plane *cursor_plane_get(struct wlr_output *output) {
	struct wlr_addon *addon =
		wlr_addon_find(&output->addons, NULL, &cursor_plane_addon_impl);
	return addon ? wl_container_of(addon, (struct cursor_plane *)NULL, addon)
				 : NULL;
}

static const struct wlr_drm_format_set *
shim_get_cursor_formats(struct wlr_output *output, uint32_t buffer_caps) {
	if (cursor_plane_get(output))
		return &render_side_formats;
	return orig_get_cursor_formats(output, buffer_caps);
}

/* Read src (GPU-rendered) into dst (LINEAR, CPU-mappable dmabuf). */
static bool copy_to_linear(struct wlr_buffer *src, struct wlr_buffer *dst) {
	struct wlr_dmabuf_attributes attr;
	if (!wlr_buffer_get_dmabuf(dst, &attr) || attr.n_planes != 1)
		return false;

	struct wlr_texture *tex = wlr_texture_from_buffer(server.renderer, src);
	if (!tex)
		return false;

	size_t size = (size_t)attr.offset[0] + (size_t)attr.stride[0] * dst->height;
	uint8_t *map =
		mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, attr.fd[0], 0);
	if (map == MAP_FAILED) {
		wlr_texture_destroy(tex);
		return false;
	}

	struct dma_buf_sync sync = {.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_WRITE};
	ioctl(attr.fd[0], DMA_BUF_IOCTL_SYNC, &sync);

	uint8_t *data = map + attr.offset[0];
	bool ok = wlr_texture_read_pixels(
		tex, &(struct wlr_texture_read_pixels_options){
				 .data = data,
				 .format = DRM_FORMAT_ARGB8888,
				 .stride = attr.stride[0],
			 });
	if (!ok) {
		/* GLES without BGRA readback: read RGBA and swap R and B. */
		ok = wlr_texture_read_pixels(
			tex, &(struct wlr_texture_read_pixels_options){
					 .data = data,
					 .format = DRM_FORMAT_ABGR8888,
					 .stride = attr.stride[0],
				 });
		for (int y = 0; ok && y < dst->height; y++) {
			uint32_t *row = (uint32_t *)(data + (size_t)y * attr.stride[0]);
			for (int x = 0; x < dst->width; x++) {
				uint32_t p = row[x];
				row[x] = (p & 0xff00ff00) | ((p & 0xff) << 16) |
						 ((p >> 16) & 0xff);
			}
		}
	}

	sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE;
	ioctl(attr.fd[0], DMA_BUF_IOCTL_SYNC, &sync);
	munmap(map, size);
	wlr_texture_destroy(tex);
	return ok;
}

static const struct wlr_drm_format linear_argb = {
	.format = DRM_FORMAT_ARGB8888,
	.len = 1,
	.capacity = 1,
	.modifiers = (uint64_t[]){DRM_FORMAT_MOD_LINEAR},
};

static bool cache_matches(const struct cursor_cache_entry *e,
						  struct wlr_output *output, struct wlr_buffer *src) {
	return e->buffer && e->manager == pending_manager &&
		   e->scale == output->scale && e->transform == output->transform &&
		   e->width == src->width && e->height == src->height &&
		   strcmp(e->name, pending_name) == 0;
}

/* Cached LINEAR copy of a named xcursor image, uploading it on a miss. */
static struct wlr_buffer *cursor_cache_get(struct cursor_plane *cp,
										   struct wlr_output *output,
										   struct wlr_buffer *src) {
	struct cursor_cache_entry *slot = &cp->cache[0];
	for (int i = 0; i < CURSOR_CACHE_SIZE; i++) {
		struct cursor_cache_entry *e = &cp->cache[i];
		if (cache_matches(e, output, src)) {
			e->used = ++cp->clock;
			return e->buffer;
		}
		if (!e->buffer || e->used < slot->used)
			slot = e;
		if (!slot->buffer)
			break;
	}

	struct wlr_buffer *buf = wlr_allocator_create_buffer(
		server.allocator, src->width, src->height, &linear_argb);
	if (!buf)
		return NULL;
	if (!copy_to_linear(src, buf)) {
		wlr_buffer_drop(buf);
		return NULL;
	}
	if (slot->buffer)
		wlr_buffer_drop(slot->buffer);
	*slot = (struct cursor_cache_entry){
		.manager = pending_manager,
		.scale = output->scale,
		.transform = output->transform,
		.width = src->width,
		.height = src->height,
		.used = ++cp->clock,
		.buffer = buf,
	};
	snprintf(slot->name, sizeof(slot->name), "%s", pending_name);
	return buf;
}

static bool shim_set_cursor(struct wlr_output *output, struct wlr_buffer *buffer,
							int hotspot_x, int hotspot_y) {
	struct cursor_plane *cp = cursor_plane_get(output);
	if (!cp || !buffer)
		return orig_set_cursor(output, buffer, hotspot_x, hotspot_y);

	if (pending_name && strlen(pending_name) < sizeof(cp->cache[0].name)) {
		struct wlr_buffer *cached = cursor_cache_get(cp, output, buffer);
		if (cached)
			return orig_set_cursor(output, cached, hotspot_x, hotspot_y);
	}

	if (!cp->linear || cp->linear->width != buffer->width ||
		cp->linear->height != buffer->height) {
		wlr_swapchain_destroy(cp->linear);
		cp->linear = wlr_swapchain_create(server.allocator, buffer->width,
										  buffer->height, &linear_argb);
		if (!cp->linear)
			return false;
	}

	struct wlr_buffer *dst = wlr_swapchain_acquire(cp->linear);
	if (!dst)
		return false;
	bool ok = copy_to_linear(buffer, dst) &&
			  orig_set_cursor(output, dst, hotspot_x, hotspot_y);
	wlr_buffer_unlock(dst);
	return ok;
}

static bool patch_impl(const struct wlr_output_impl *impl) {
	if (impl->set_cursor == shim_set_cursor)
		return true;
	if (orig_set_cursor) /* a second, different DRM impl table: leave it */
		return false;

	long page = sysconf(_SC_PAGESIZE);
	uintptr_t start = (uintptr_t)impl & ~(uintptr_t)(page - 1);
	uintptr_t end = ((uintptr_t)impl + sizeof(*impl) + page - 1) &
					~(uintptr_t)(page - 1);
	if (mprotect((void *)start, end - start, PROT_READ | PROT_WRITE) != 0)
		return false;

	struct wlr_output_impl *w = (struct wlr_output_impl *)impl;
	orig_get_cursor_formats = w->get_cursor_formats;
	orig_set_cursor = w->set_cursor;
	w->get_cursor_formats = shim_get_cursor_formats;
	w->set_cursor = shim_set_cursor;

	mprotect((void *)start, end - start, PROT_READ);
	return true;
}

/* True when the cursor plane takes LINEAR but the renderer can draw none of
 * the plane's modifiers: exactly the case wlroots gives up on. */
static bool cursor_plane_unreachable(struct wlr_output *output) {
	const struct wlr_drm_format_set *(*get)(struct wlr_output *, uint32_t) =
		output->impl->get_cursor_formats == shim_get_cursor_formats
			? orig_get_cursor_formats
			: output->impl->get_cursor_formats;
	if (!get || !output->impl->set_cursor)
		return false;

	const struct wlr_drm_format_set *display =
		get(output, server.allocator->buffer_caps);
	const struct wlr_drm_format_set *render =
		render_formats();
	if (!display || !render)
		return false;

	const struct wlr_drm_format *d =
		wlr_drm_format_set_get(display, DRM_FORMAT_ARGB8888);
	const struct wlr_drm_format *r =
		wlr_drm_format_set_get(render, DRM_FORMAT_ARGB8888);
	if (!d || !r)
		return false;

	bool linear = false;
	for (size_t i = 0; i < d->len; i++) {
		if (wlr_drm_format_set_has(render, DRM_FORMAT_ARGB8888,
								   d->modifiers[i]))
			return false; /* wlroots handles it */
		if (d->modifiers[i] == DRM_FORMAT_MOD_LINEAR)
			linear = true;
	}
	return linear;
}

void cursor_plane_setup(struct wlr_output *output) {
	const char *off = getenv("S9WM_SOFTWARE_CURSOR");
	if ((off && *off && strcmp(off, "0") != 0) || !wlr_output_is_drm(output) ||
		!server.renderer || !server.allocator ||
		!(server.allocator->buffer_caps & WLR_BUFFER_CAP_DMABUF))
		return;

	/* Also runs after a GPU reset: drop buffers from the old allocator and
	 * take the new renderer's formats. */
	struct cursor_plane *cp = cursor_plane_get(output);
	if (cp) {
		wlr_swapchain_destroy(cp->linear);
		cp->linear = NULL;
		cursor_cache_clear(cp);
	}

	if (!cursor_plane_unreachable(output)) {
		if (cp)
			cursor_plane_addon_destroy(&cp->addon);
		return;
	}

	wlr_drm_format_set_finish(&render_side_formats);
	const struct wlr_drm_format *r = wlr_drm_format_set_get(
		render_formats(), DRM_FORMAT_ARGB8888);
	for (size_t i = 0; i < r->len; i++)
		wlr_drm_format_set_add(&render_side_formats, DRM_FORMAT_ARGB8888,
							   r->modifiers[i]);

	if (!patch_impl(output->impl)) {
		wlr_log(WLR_ERROR, "cursor plane: can't hook %s, software cursor",
				output->name);
		return;
	}

	if (!cp) {
		cp = calloc(1, sizeof(*cp));
		if (!cp)
			return;
		wlr_addon_init(&cp->addon, &output->addons, NULL,
					   &cursor_plane_addon_impl);
	}
	wlr_log(WLR_INFO, "cursor plane: CPU upload for hardware cursor on %s",
			output->name);
}

void cursor_plane_set_xcursor(struct wlr_cursor *cursor,
							  struct wlr_xcursor_manager *manager,
							  const char *name) {
	pending_name = name;
	pending_manager = manager;
	wlr_cursor_set_xcursor(cursor, manager, name);
	pending_name = NULL;
	pending_manager = NULL;
}

void cursor_plane_invalidate(void) {
	struct wlr_output *output;
	Monitor *m;
	wl_list_for_each(m, &server.monitors, link) {
		output = m->wlr_output;
		struct cursor_plane *cp = output ? cursor_plane_get(output) : NULL;
		if (cp)
			cursor_cache_clear(cp);
	}
}
