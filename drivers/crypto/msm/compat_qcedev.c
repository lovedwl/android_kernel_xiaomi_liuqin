// SPDX-License-Identifier: GPL-2.0-only
/*
 * QTI CE 32-bit compatibility syscall for 64-bit systems
 *
 * Copyright (c) 2014-2020, The Linux Foundation. All rights reserved.
 *
 * 6.12 port: compat_alloc_user_space() is gone (set_fs removal), so the
 * conversion helpers now build native structs in kernel memory and the
 * compat ioctl calls qcedev_ioctl_karg() instead of round-tripping through
 * user space.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/uaccess.h>
#include <linux/qcedev.h>
#include <linux/compat.h>
#include "compat_qcedev.h"
#include "qcedevi.h"

static int compat_get_qcedev_pmem_info(
		struct compat_qcedev_pmem_info __user *pmem32,
		struct qcedev_pmem_info *pmem)
{
	compat_int_t fd_src, fd_dst;
	compat_ulong_t offset, len;
	int err = 0, i;

	err |= get_user(fd_src, &pmem32->fd_src);
	pmem->fd_src = fd_src;

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		err |= get_user(offset, &pmem32->src[i].offset);
		pmem->src[i].offset = offset;
		err |= get_user(len, &pmem32->src[i].len);
		pmem->src[i].len = len;
	}

	err |= get_user(fd_dst, &pmem32->fd_dst);
	pmem->fd_dst = fd_dst;

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		err |= get_user(offset, &pmem32->dst[i].offset);
		pmem->dst[i].offset = offset;
		err |= get_user(len, &pmem32->dst[i].len);
		pmem->dst[i].len = len;
	}

	return err;
}

static int compat_put_qcedev_pmem_info(
		struct compat_qcedev_pmem_info __user *pmem32,
		struct qcedev_pmem_info *pmem)
{
	compat_int_t fd_src, fd_dst;
	compat_ulong_t offset, len;
	int err = 0, i;

	fd_src = pmem->fd_src;
	err |= put_user(fd_src, &pmem32->fd_src);

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		offset = pmem->src[i].offset;
		err |= put_user(offset, &pmem32->src[i].offset);
		len = pmem->src[i].len;
		err |= put_user(len, &pmem32->src[i].len);
	}

	fd_dst = pmem->fd_dst;
	err |= put_user(fd_dst, &pmem32->fd_dst);

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		offset = pmem->dst[i].offset;
		err |= put_user(offset, &pmem32->dst[i].offset);
		len = pmem->dst[i].len;
		err |= put_user(len, &pmem32->dst[i].len);
	}

	return err;
}

static int compat_get_qcedev_vbuf_info(
		struct compat_qcedev_vbuf_info __user *vbuf32,
		struct qcedev_vbuf_info *vbuf)
{
	compat_uptr_t vaddr;
	compat_ulong_t len;
	int err = 0, i;

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		err |= get_user(vaddr, &vbuf32->src[i].vaddr);
		vbuf->src[i].vaddr = (__u8 __user *)compat_ptr(vaddr);
		err |= get_user(len, &vbuf32->src[i].len);
		vbuf->src[i].len = len;
	}

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		err |= get_user(vaddr, &vbuf32->dst[i].vaddr);
		vbuf->dst[i].vaddr = (__u8 __user *)compat_ptr(vaddr);
		err |= get_user(len, &vbuf32->dst[i].len);
		vbuf->dst[i].len = len;
	}

	return err;
}

static int compat_put_qcedev_vbuf_info(
		struct compat_qcedev_vbuf_info __user *vbuf32,
		struct qcedev_vbuf_info *vbuf)
{
	compat_uptr_t vaddr;
	compat_ulong_t len;
	int err = 0, i;

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		vaddr = (compat_uptr_t)(unsigned long)vbuf->src[i].vaddr;
		err |= put_user(vaddr, &vbuf32->src[i].vaddr);
		len = vbuf->src[i].len;
		err |= put_user(len, &vbuf32->src[i].len);
	}

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		vaddr = (compat_uptr_t)(unsigned long)vbuf->dst[i].vaddr;
		err |= put_user(vaddr, &vbuf32->dst[i].vaddr);
		len = vbuf->dst[i].len;
		err |= put_user(len, &vbuf32->dst[i].len);
	}

	return err;
}

static int compat_get_qcedev_cipher_op_req(
		struct compat_qcedev_cipher_op_req __user *data32,
		struct qcedev_cipher_op_req *data)
{
	compat_ulong_t tmp;
	uint8_t b;
	int err = 0, i;

	err |= get_user(b, &data32->use_pmem);
	data->use_pmem = b;

	if (data->use_pmem)
		err |= compat_get_qcedev_pmem_info(&data32->pmem, &data->pmem);
	else
		err |= compat_get_qcedev_vbuf_info(&data32->vbuf, &data->vbuf);

	err |= get_user(tmp, &data32->entries);
	data->entries = tmp;
	err |= get_user(tmp, &data32->data_len);
	data->data_len = tmp;

	err |= get_user(b, &data32->in_place_op);
	data->in_place_op = b;

	for (i = 0; i < QCEDEV_MAX_KEY_SIZE; i++) {
		err |= get_user(b, &data32->enckey[i]);
		data->enckey[i] = b;
	}

	err |= get_user(tmp, &data32->encklen);
	data->encklen = tmp;

	for (i = 0; i < QCEDEV_MAX_IV_SIZE; i++) {
		err |= get_user(b, &data32->iv[i]);
		data->iv[i] = b;
	}

	err |= get_user(tmp, &data32->ivlen);
	data->ivlen = tmp;
	err |= get_user(tmp, &data32->byteoffset);
	data->byteoffset = tmp;
	err |= get_user(tmp, &data32->alg);
	data->alg = tmp;
	err |= get_user(tmp, &data32->mode);
	data->mode = tmp;
	err |= get_user(tmp, &data32->op);
	data->op = tmp;

	return err;
}

static int compat_put_qcedev_cipher_op_req(
		struct compat_qcedev_cipher_op_req __user *data32,
		struct qcedev_cipher_op_req *data)
{
	compat_ulong_t tmp;
	uint8_t b;
	int err = 0, i;

	b = data->use_pmem;
	err |= put_user(b, &data32->use_pmem);

	if (data->use_pmem)
		err |= compat_put_qcedev_pmem_info(&data32->pmem, &data->pmem);
	else
		err |= compat_put_qcedev_vbuf_info(&data32->vbuf, &data->vbuf);

	tmp = data->entries;
	err |= put_user(tmp, &data32->entries);
	tmp = data->data_len;
	err |= put_user(tmp, &data32->data_len);
	b = data->in_place_op;
	err |= put_user(b, &data32->in_place_op);

	for (i = 0; i < QCEDEV_MAX_KEY_SIZE; i++) {
		b = data->enckey[i];
		err |= put_user(b, &data32->enckey[i]);
	}

	tmp = data->encklen;
	err |= put_user(tmp, &data32->encklen);

	for (i = 0; i < QCEDEV_MAX_IV_SIZE; i++) {
		b = data->iv[i];
		err |= put_user(b, &data32->iv[i]);
	}

	tmp = data->ivlen;
	err |= put_user(tmp, &data32->ivlen);
	tmp = data->byteoffset;
	err |= put_user(tmp, &data32->byteoffset);
	tmp = data->alg;
	err |= put_user(tmp, &data32->alg);
	tmp = data->mode;
	err |= put_user(tmp, &data32->mode);
	tmp = data->op;
	err |= put_user(tmp, &data32->op);

	return err;
}

static int compat_xfer_qcedev_map_buf_req(
		struct compat_qcedev_map_buf_req __user *data32,
		struct qcedev_map_buf_req *data, bool to_get)
{
	int rc = 0, i;
	compat_long_t fd;
	compat_ulong_t num_fds, fd_size, fd_offset;
	compat_u64 buf_vaddr;

	if (to_get) {
		for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
			rc |= get_user(fd, &data32->fd[i]);
			data->fd[i] = fd;
			rc |= get_user(fd_size, &data32->fd_size[i]);
			data->fd_size[i] = fd_size;
			rc |= get_user(fd_offset, &data32->fd_offset[i]);
			data->fd_offset[i] = fd_offset;
			rc |= get_user(buf_vaddr, &data32->buf_vaddr[i]);
			data->buf_vaddr[i] = buf_vaddr;
		}
		rc |= get_user(num_fds, &data32->num_fds);
		data->num_fds = num_fds;
	} else {
		for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
			fd = data->fd[i];
			rc |= put_user(fd, &data32->fd[i]);
			fd_size = data->fd_size[i];
			rc |= put_user(fd_size, &data32->fd_size[i]);
			fd_offset = data->fd_offset[i];
			rc |= put_user(fd_offset, &data32->fd_offset[i]);
			buf_vaddr = data->buf_vaddr[i];
			rc |= put_user(buf_vaddr, &data32->buf_vaddr[i]);
		}
		num_fds = data->num_fds;
		rc |= put_user(num_fds, &data32->num_fds);
	}

	return rc;
}

static int compat_xfer_qcedev_unmap_buf_req(
		struct compat_qcedev_unmap_buf_req __user *data32,
		struct qcedev_unmap_buf_req *data, bool to_get)
{
	int i, rc = 0;
	compat_long_t fd;
	compat_ulong_t num_fds;

	if (to_get) {
		for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
			rc |= get_user(fd, &data32->fd[i]);
			data->fd[i] = fd;
		}
		rc |= get_user(num_fds, &data32->num_fds);
		data->num_fds = num_fds;
	} else {
		for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
			fd = data->fd[i];
			rc |= put_user(fd, &data32->fd[i]);
		}
		num_fds = data->num_fds;
		rc |= put_user(num_fds, &data32->num_fds);
	}

	return rc;
}

static int compat_get_qcedev_sha_op_req(
		struct compat_qcedev_sha_op_req __user *data32,
		struct qcedev_sha_op_req *data)
{
	compat_uptr_t authkey, vaddr;
	compat_ulong_t tmp;
	uint8_t digest;
	int err = 0, i;

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		err |= get_user(vaddr, &data32->data[i].vaddr);
		data->data[i].vaddr = (__u8 __user *)compat_ptr(vaddr);
		err |= get_user(tmp, &data32->data[i].len);
		data->data[i].len = tmp;
	}

	err |= get_user(tmp, &data32->entries);
	data->entries = tmp;
	err |= get_user(tmp, &data32->data_len);
	data->data_len = tmp;

	for (i = 0; i < QCEDEV_MAX_SHA_DIGEST; i++) {
		err |= get_user(digest, &data32->digest[i]);
		data->digest[i] = digest;
	}

	err |= get_user(tmp, &data32->diglen);
	data->diglen = tmp;
	err |= get_user(authkey, &data32->authkey);
	data->authkey = (__u8 __user *)compat_ptr(authkey);
	err |= get_user(tmp, &data32->authklen);
	data->authklen = tmp;
	err |= get_user(tmp, &data32->alg);
	data->alg = tmp;

	return err;
}

static int compat_put_qcedev_sha_op_req(
		struct compat_qcedev_sha_op_req __user *data32,
		struct qcedev_sha_op_req *data)
{
	compat_uptr_t authkey, vaddr;
	compat_ulong_t tmp;
	uint8_t digest;
	int err = 0, i;

	for (i = 0; i < QCEDEV_MAX_BUFFERS; i++) {
		vaddr = (compat_uptr_t)(unsigned long)data->data[i].vaddr;
		err |= put_user(vaddr, &data32->data[i].vaddr);
		tmp = data->data[i].len;
		err |= put_user(tmp, &data32->data[i].len);
	}

	tmp = data->entries;
	err |= put_user(tmp, &data32->entries);
	tmp = data->data_len;
	err |= put_user(tmp, &data32->data_len);

	for (i = 0; i < QCEDEV_MAX_SHA_DIGEST; i++) {
		digest = data->digest[i];
		err |= put_user(digest, &data32->digest[i]);
	}

	tmp = data->diglen;
	err |= put_user(tmp, &data32->diglen);
	authkey = (compat_uptr_t)(unsigned long)data->authkey;
	err |= put_user(authkey, &data32->authkey);
	tmp = data->authklen;
	err |= put_user(tmp, &data32->authklen);
	tmp = data->alg;
	err |= put_user(tmp, &data32->alg);

	return err;
}

static unsigned int convert_cmd(unsigned int cmd)
{
	switch (cmd) {
	case COMPAT_QCEDEV_IOCTL_ENC_REQ:
		return QCEDEV_IOCTL_ENC_REQ;
	case COMPAT_QCEDEV_IOCTL_DEC_REQ:
		return QCEDEV_IOCTL_DEC_REQ;
	case COMPAT_QCEDEV_IOCTL_SHA_INIT_REQ:
		return QCEDEV_IOCTL_SHA_INIT_REQ;
	case COMPAT_QCEDEV_IOCTL_SHA_UPDATE_REQ:
		return QCEDEV_IOCTL_SHA_UPDATE_REQ;
	case COMPAT_QCEDEV_IOCTL_SHA_FINAL_REQ:
		return QCEDEV_IOCTL_SHA_FINAL_REQ;
	case COMPAT_QCEDEV_IOCTL_GET_SHA_REQ:
		return QCEDEV_IOCTL_GET_SHA_REQ;
	case COMPAT_QCEDEV_IOCTL_GET_CMAC_REQ:
		return QCEDEV_IOCTL_GET_CMAC_REQ;
	case COMPAT_QCEDEV_IOCTL_MAP_BUF_REQ:
		return QCEDEV_IOCTL_MAP_BUF_REQ;
	case COMPAT_QCEDEV_IOCTL_UNMAP_BUF_REQ:
		return QCEDEV_IOCTL_UNMAP_BUF_REQ;
	default:
		return cmd;
	}
}

long compat_qcedev_ioctl(struct file *file,
		unsigned int cmd, unsigned long arg)
{
	long ret;

	switch (cmd) {
	case COMPAT_QCEDEV_IOCTL_ENC_REQ:
	case COMPAT_QCEDEV_IOCTL_DEC_REQ: {
		struct compat_qcedev_cipher_op_req __user *data32;
		struct qcedev_cipher_op_req data = { };
		int err;

		data32 = compat_ptr(arg);
		err = compat_get_qcedev_cipher_op_req(data32, &data);
		if (err)
			return err;

		ret = qcedev_ioctl_karg(file, convert_cmd(cmd), &data);
		err = compat_put_qcedev_cipher_op_req(data32, &data);
		return ret ? ret : err;
	}
	case COMPAT_QCEDEV_IOCTL_SHA_INIT_REQ:
	case COMPAT_QCEDEV_IOCTL_SHA_UPDATE_REQ:
	case COMPAT_QCEDEV_IOCTL_SHA_FINAL_REQ:
	case COMPAT_QCEDEV_IOCTL_GET_CMAC_REQ:
	case COMPAT_QCEDEV_IOCTL_GET_SHA_REQ: {
		struct compat_qcedev_sha_op_req __user *data32;
		struct qcedev_sha_op_req data = { };
		int err;

		data32 = compat_ptr(arg);
		err = compat_get_qcedev_sha_op_req(data32, &data);
		if (err)
			return err;

		ret = qcedev_ioctl_karg(file, convert_cmd(cmd), &data);
		err = compat_put_qcedev_sha_op_req(data32, &data);
		return ret ? ret : err;
	}
	case COMPAT_QCEDEV_IOCTL_MAP_BUF_REQ: {
		struct compat_qcedev_map_buf_req __user *data32;
		struct qcedev_map_buf_req data = { };
		int err;

		data32 = compat_ptr(arg);
		err = compat_xfer_qcedev_map_buf_req(data32, &data, true);
		if (err)
			return err;

		ret = qcedev_ioctl_karg(file, convert_cmd(cmd), &data);
		err = compat_xfer_qcedev_map_buf_req(data32, &data, false);
		return ret ? ret : err;
	}
	case COMPAT_QCEDEV_IOCTL_UNMAP_BUF_REQ: {
		struct compat_qcedev_unmap_buf_req __user *data32;
		struct qcedev_unmap_buf_req data = { };
		int err;

		data32 = compat_ptr(arg);
		err = compat_xfer_qcedev_unmap_buf_req(data32, &data, true);
		if (err)
			return err;

		ret = qcedev_ioctl_karg(file, convert_cmd(cmd), &data);
		err = compat_xfer_qcedev_unmap_buf_req(data32, &data, false);
		return ret ? ret : err;
	}
	default:
		return -ENOIOCTLCMD;
	}

	return 0;
}
