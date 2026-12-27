#ifndef __MDP_M4U_H__
#define __MDP_M4U_H__

struct device;

/* The device the dma-bufs of MDP jobs are attached to. */
void mdp_dmabuf_set_dev(struct device *dev);
/* Maps a dma-buf fd for an M4U port; returns a handle for mdp_dmabuf_unmap(). */
void *mdp_dmabuf_map(int fd, int port, unsigned long *mva);
void mdp_dmabuf_unmap(void *handle);

#endif
