#include <lv2/lv2.h>
#include <lv2/error.h>
#include <lv2/libc.h>
#include <lv2/io.h>
#include <lv2/memory.h>
#include "common.h"
#include "config.h"
#include "region.h"
#include "modulespatch.h"

#define COBRA_CONFIG_FILE	"/dev_hdd0/vm/cobra_cfg.bin"
#define COBRA_CONFIG_HEADER_SIZE	(offsetof(CobraConfig, bd_video_region))
#define COBRA_CONFIG_MAX_SIZE	4096

CobraConfig config;

static void check_and_correct(CobraConfig *cfg)
{
	uint32_t i;
	int found = 0;
	
	for (i = 1; i <= BD_VIDEO_REGION_MAX; i *= 2)
	{
		if (cfg->bd_video_region == i)
		{
			found = 1;
			break;
		}
	}
	
	if (!found)
		cfg->bd_video_region = 0;
	else
		found = 0;
	
	for (i = 1; i <= DVD_VIDEO_REGION_MAX; i *= 2)
	{
		if (cfg->dvd_video_region == i)
		{
			found = 1;
			break;
		}
	}
	
	if (!found)
		cfg->dvd_video_region = 0;	
	
	if (cfg->ps2softemu > 1)
		cfg->ps2softemu = 0;
	
	if (cfg->spoof_version > MAX_SPOOF_VERSION)	
		cfg->spoof_version = 0;	
	else 
	{
		uint8_t h, l;
		
		h = (cfg->spoof_version&0xFF)>>4;
		l = cfg->spoof_version&0xF;
		
		if (h > 9 || l > 9)		
			cfg->spoof_version = 0;		
	}
	
	if (cfg->spoof_revision > MAX_SPOOF_REVISION)
		cfg->spoof_revision = 0;
		
	if (cfg->size > sizeof(CobraConfig))
		cfg->size = sizeof(CobraConfig);
}

static uint16_t checksum(CobraConfig *cfg)
{
	if (cfg->size < COBRA_CONFIG_HEADER_SIZE || cfg->size > sizeof(CobraConfig))
		return 0;

	uint8_t *buf = &cfg->bd_video_region;
	uint16_t size = cfg->size - COBRA_CONFIG_HEADER_SIZE;
	uint16_t cs = 0;
	
	for (int i = 0; i < size; i++)	
		cs += buf[i];	
	
	return cs;
}

int read_cobra_config(void)
{
	int fd;
	int ret = ENODEV;
	uint64_t r = 0;

	memset(&config, 0, sizeof(config));

	if (cellFsOpen(COBRA_CONFIG_FILE, CELL_FS_O_RDONLY, &fd, 0, NULL, 0) == 0)
	{
		ret = cellFsRead(fd, &config, sizeof(config), &r);
		cellFsClose(fd);
	}

	if (ret != SUCCEEDED || config.size < COBRA_CONFIG_HEADER_SIZE ||
		config.size > sizeof(config) || config.size > r || checksum(&config) != config.checksum)
		memset(&config, 0, sizeof(config));
	else
	{
		memset((uint8_t *)&config + config.size, 0, sizeof(config) - config.size);
		check_and_correct(&config);
	}

	config.size = sizeof(config);
	config.checksum = checksum(&config);

	bd_video_region = config.bd_video_region;
	dvd_video_region = config.dvd_video_region;
	
	// Removed. Now condition_ps2softemu has another meaning and it is set automatically in storage_ext if no BC console
	//condition_ps2softemu = config.ps2softemu;
	/* #ifdef  DEBUG
		DPRINTF("Configuration read. bd_video_region=%d,dvd_video_region=%d\nspoof_version = %04X, spoof_revision = %d\n", bd_video_region, dvd_video_region, config.spoof_version, config.spoof_revision);
	#endif */
	
	return 0;
}

int write_cobra_config(void)
{
	int fd;
	uint64_t w = 0;
	int ret = 0;
	
	if (cellFsOpen(COBRA_CONFIG_FILE, CELL_FS_O_WRONLY|CELL_FS_O_CREAT|CELL_FS_O_TRUNC, &fd, 0666, NULL, 0) != 0)	
		return ENODEV;	
	
	if (cellFsWrite(fd, &config, sizeof(config), &w) != 0 || w != sizeof(config))
		ret = ENODEV;
	
	cellFsClose(fd);	
	return ret;
}

int sys_read_cobra_config(CobraConfig *cfg)
{
	uint16_t size;
	cfg = get_secure_user_ptr(cfg);

	int ret = copy_from_user(cfg, &size, sizeof(size));
	if (ret != SUCCEEDED)
		return ret;

	if (size < COBRA_CONFIG_HEADER_SIZE || size > COBRA_CONFIG_MAX_SIZE)
		return EINVAL;

	CobraConfig *out = alloc(size, 0x27);
	if (!out)
		return ENOMEM;

	memset(out, 0, size);
	uint16_t copy_size = (size > sizeof(config)) ? sizeof(config) : size;
	memcpy(out, &config, copy_size);
	out->size = copy_size;
	out->checksum = checksum(out);
	out->size = size;

	ret = copy_to_user(out, cfg, size);
	dealloc(out, 0x27);
	return ret;
}

int sys_write_cobra_config(CobraConfig *cfg)
{
	uint16_t size;
	cfg = get_secure_user_ptr(cfg);

	int ret = copy_from_user(cfg, &size, sizeof(size));
	if (ret != SUCCEEDED)
		return ret;

	if (size < COBRA_CONFIG_HEADER_SIZE || size > COBRA_CONFIG_MAX_SIZE)
		return EINVAL;

	if (size > sizeof(config))
		size = sizeof(config);

	CobraConfig new_config = config;
	ret = copy_from_user(cfg, &new_config, size);
	if (ret != SUCCEEDED)
		return ret;

	new_config.size = size;
	check_and_correct(&new_config);
	new_config.checksum = checksum(&new_config);

	ret = copy_to_user(&new_config, cfg, size);
	if (ret != SUCCEEDED)
		return ret;

	new_config.size = sizeof(config);
	new_config.checksum = checksum(&new_config);
	config = new_config;
	bd_video_region = config.bd_video_region;
	dvd_video_region = config.dvd_video_region;
	
	// Removed. Now condition_ps2softemu has another meaning and it is set automatically in storage_ext if no BC console
	//condition_ps2softemu = config.ps2softemu;
	
	return write_cobra_config();
}



