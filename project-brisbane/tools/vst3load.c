/* vst3load: load a VST3 module the way a host does, without the VST3 SDK.
 * Linux: dlopen(RTLD_NOW|RTLD_LOCAL), ModuleEntry, GetPluginFactory, factory info and class names,
 * release, ModuleExit, dlclose. Used by check-vst3-distros.sh (T-V19, Spec S-V12).
 * Windows (P3.6, T-V20): LoadLibrary, InitDll, ..., ExitDll, FreeLibrary; cross-built with
 * llvm-mingw and run under Wine by check-vst3-win.sh.
 * Brisbane project, GPLv3+.   usage: vst3load <module> ...   exit 0 = all loaded */
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#define MOD_OPEN(p)   ((void *) LoadLibraryA(p))
#define MOD_SYM(h, n) ((void *) GetProcAddress((HMODULE) (h), n))
#define MOD_CLOSE(h)  FreeLibrary((HMODULE) (h))
#define ENTRY_NAME    "InitDll"
#define EXIT_NAME     "ExitDll"
typedef int (*EntryFn)(void);
#define CALL_ENTRY(e, h) ((void) (h), (e) ())
static const char *
mod_error(void)
{
	static char buf[32];
	snprintf(buf, sizeof buf, "error %lu", (unsigned long) GetLastError());
	return buf;
}
#else
#include <dlfcn.h>
#define MOD_OPEN(p)      dlopen(p, RTLD_NOW | RTLD_LOCAL)
#define MOD_SYM(h, n)    dlsym(h, n)
#define MOD_CLOSE(h)     dlclose(h)
#define ENTRY_NAME       "ModuleEntry"
#define EXIT_NAME        "ModuleExit"
typedef int (*EntryFn)(void *);
#define CALL_ENTRY(e, h) (e)(h)
#define mod_error        dlerror
#endif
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
	void *h = MOD_OPEN(path);
	if (!h)
	{
		printf("FAIL %s: %s\n", path, mod_error());
		return 1;
	}
	EntryFn entry = (EntryFn) MOD_SYM(h, ENTRY_NAME);
	int (*leave)(void) = (int (*)(void)) MOD_SYM(h, EXIT_NAME);
	Factory *(*get)(void) = (Factory * (*) (void) ) MOD_SYM(h, "GetPluginFactory");
	if (!entry || !leave || !get)
	{
		printf("FAIL %s: missing entry point\n", path);
		MOD_CLOSE(h);
		return 1;
	}
	if (!CALL_ENTRY(entry, h))
	{
		printf("FAIL %s: " ENTRY_NAME " returned false\n", path);
		MOD_CLOSE(h);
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
	MOD_CLOSE(h);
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
