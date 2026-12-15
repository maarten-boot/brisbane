/* vst3load: load a Linux VST3 module the way a host does, without the VST3 SDK.
 * dlopen(RTLD_NOW|RTLD_LOCAL), ModuleEntry, GetPluginFactory, factory info and class names,
 * release, ModuleExit, dlclose. Used by check-vst3-distros.sh (T-V19, Spec S-V12).
 * Brisbane project, GPLv3+.   usage: vst3load <module.so> ...   exit 0 = all loaded */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
	char vendor[64], url[256], email[128];
	int32_t flags;
} PFactoryInfo;
typedef struct
{
	char cid[16];
	int32_t cardinality;
	char category[32], name[64];
} PClassInfo;
typedef struct Factory Factory;
typedef struct
{
	int32_t (*queryInterface)(Factory *, const char *, void **);
	uint32_t (*addRef)(Factory *);
	uint32_t (*release)(Factory *);
	int32_t (*getFactoryInfo)(Factory *, PFactoryInfo *);
	int32_t (*countClasses)(Factory *);
	int32_t (*getClassInfo)(Factory *, int32_t, PClassInfo *);
} FactoryVtbl;
struct Factory
{
	const FactoryVtbl *vt;
};

static int
load(const char *path)
{
	void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if (!h)
	{
		printf("FAIL %s: %s\n", path, dlerror());
		return 1;
	}
	int (*entry)(void *) = (int (*)(void *)) dlsym(h, "ModuleEntry");
	int (*leave)(void) = (int (*)(void)) dlsym(h, "ModuleExit");
	Factory *(*get)(void) = (Factory * (*) (void) ) dlsym(h, "GetPluginFactory");
	if (!entry || !leave || !get)
	{
		printf("FAIL %s: missing entry point\n", path);
		dlclose(h);
		return 1;
	}
	if (!entry(h))
	{
		printf("FAIL %s: ModuleEntry returned false\n", path);
		dlclose(h);
		return 1;
	}
	Factory *f = get();
	int rc = 1;
	if (f)
	{
		PFactoryInfo fi;
		memset(&fi, 0, sizeof fi);
		f->vt->getFactoryInfo(f, &fi);
		int32_t n = f->vt->countClasses(f);
		printf("OK   %s: vendor \"%.64s\", %d classes:", path, fi.vendor, (int) n);
		for (int32_t i = 0; i < n; i++)
		{
			PClassInfo ci;
			memset(&ci, 0, sizeof ci);
			if (f->vt->getClassInfo(f, i, &ci) == 0)
			{
				printf(" [%.32s] %.64s;", ci.category, ci.name);
			}
		}
		printf("\n");
		f->vt->release(f);
		rc = n > 0 ? 0 : 1;
	}
	else
	{
		printf("FAIL %s: GetPluginFactory returned NULL\n", path);
	}
	leave();
	dlclose(h);
	return rc;
}

int
main(int argc, char **argv)
{
	int bad = 0;
	for (int i = 1; i < argc; i++)
	{
		bad += load(argv[i]);
	}
	return bad ? 1 : 0;
}
