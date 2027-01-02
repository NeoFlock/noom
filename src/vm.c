#include "vm.h"
#include "helper.h"
#include "noom.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include "stb_sprintf.h"

const noomV_Value noomV_nil = {
    .tag = NOOMV_VNIL,
    .isptr = 0,
    .autoclose = 0,
};

noomV_Value noomV_intVal(noom_int_t i) {
	return (noomV_Value){.tag = NOOMV_VINT, .isptr = 0, .autoclose = 0, .integer = i};
}
noomV_Value noomV_numVal(noom_float_t n) {
	return (noomV_Value){.tag = NOOMV_VNUM, .isptr = 0, .autoclose = 0, .number = n};
}
noomV_Value noomV_boolVal(bool b) {
	return (noomV_Value){.tag = NOOMV_VBOOL, .isptr = 0, .autoclose = 0, .boolean = b};
}

static const char* noomV_typeOfValue(noomV_Value x) {
	switch (x.tag) {
	case NOOMV_VNIL:
		return "nil";
	case NOOMV_VBOOL:
		return "boolean";
	case NOOMV_VINT:
	case NOOMV_VNUM:
		return "number";
	case NOOMV_VLUSER:
		return "userdata";
	case NOOMV_VCFUNC:
		return "function";
	case NOOMV_VOBJ:
		switch (x.obj->tag) {
		case NOOMV_OSTR:
			return "string";
		case NOOMV_OFUNC:
		case NOOMV_OCLOSURE:
			return "function";
		case NOOMV_OTABLE:
			return "table";
		case NOOMV_OUSERDATA:
			return "userdata";
		case NOOMV_OTHREAD:
			return "coroutine";
		case NOOMV_OPOINTER:
			return noomV_typeOfValue(x.ptr->value);
		}
	}
}

noomV_DisInfo noomV_disInfo[NOOMV_INSTR_NOP2] = {
    [NOOMV_INSTR_PUSHVAL] = {
        .name = "PUSHVAL",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_PUSHCONST] = {
        .name = "PUSHCONST",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_PUSHGLOBAL] = {
        .name = "PUSHGLOBAL",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_PUSHINT] = {
        .name = "PUSHINT",
        .arg = NOOMV_DIS_sD,
    },
    [NOOMV_INSTR_PUSHNUM] = {
        .name = "PUSHNUM",
        .arg = NOOMV_DIS_sD,
    },
    [NOOMV_INSTR_PUSHNIL] = {
        .name = "PUSHNIL",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_PUSHBOOLS] = {
        .name = "PUSHBOOLS",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_PUSHUPVAL] = {
        .name = "PUSHUPVAL",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_PUSHARGS] = {
        .name = "PUSHARGS",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_CREATETABLE] = {
        .name = "CREATETABLE",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_PUSHCLOSURE] = {
        .name = "PUSHCLOSURE",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_CALL] = {
        .name = "CALL",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_GETTABLE] = {
        .name = "GETTABLE",
        .arg = NOOMV_DIS_NONE,
    },
    // pops (table, field, value), and sets `table[field] = value`
    [NOOMV_INSTR_SETTABLE] = {
        .name = "SETTABLE",
        .arg = NOOMV_DIS_NONE,
    },
    [NOOMV_INSTR_SETLIST] = {
        .name = "SETLIST",
        .arg = NOOMV_DIS_uD,
    },
    // pops table, pushes `table[consts[op.uD]]`, an optimization for indexing fields
    [NOOMV_INSTR_GETFIELD] = {
        .name = "GETFIELD",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_SETFIELD] = {
        .name = "SETFIELD",
        .arg = NOOMV_DIS_uD,
    },

    [NOOMV_INSTR_OP] = {
        .name = "OP",
        .arg = NOOMV_DIS_BC,
    },

    [NOOMV_INSTR_SETVAL] = {
        .name = "SETVAL",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_SETUPVAL] = {
        .name = "SETUPVAL",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_SETGLOBAL] = {
        .name = "SETGLOBAL",
        .arg = NOOMV_DIS_uD,
    },

    [NOOMV_INSTR_RET] = {
        .name = "RET",
        .arg = NOOMV_DIS_uD,
    },

    [NOOMV_INSTR_JMP] = {
        .name = "JMP",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_CJMP] = {
        .name = "CJMP",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_CNJMP] = {
        .name = "CNJMP",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_NEXT] = {
        .name = "NEXT",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_ITER] = {
        .name = "ITER",
        .arg = NOOMV_DIS_uD,
    },

    // For bullshit

    // Take the top value without popping it, push `value[consts[op.uD]]` like GETFIELD would, then swap the top 2 values.
    // This is for a:foo() and such
    [NOOMV_INSTR_GETMETHOD] = {
        .name = "GETMETHOD",
        .arg = NOOMV_DIS_uD,
    },
    // rotate the the top op.a items by op.sD
    [NOOMV_INSTR_ROTATE] = {
        .name = "ROTATE",
        .arg = NOOMV_DIS_sD,
    },
    [NOOMV_INSTR_POP] = {
        .name = "POP",
        .arg = NOOMV_DIS_uD,
    },
    [NOOMV_INSTR_SETSTACK] = {
        .name = "SETSTACK",
        .arg = NOOMV_DIS_uD,
    },

    [NOOMV_INSTR_CONCAT] = {
        .name = "CONCAT",
        .arg = NOOMV_DIS_uD,
    },

    [NOOMV_INSTR_CLOSE] = {
        .name = "CLOSE",
        .arg = NOOMV_DIS_uD,
    },
};

noomV_Object* noomV_allocObj(noom_LuaVM* vm, noomV_ObjTag tag, noom_uint_t size) {
	noomV_Object* o = noom_alloc(vm->ctx.allocator, size, 1);
	if (o == 0) return o;

	o->tag = tag;
	o->marked = false;
	o->next = vm->heap;
	o->nextGray = 0;
	vm->heap = o;
	vm->objCount++;
	return o;
}

noomV_String* noomV_allocStr(noom_LuaVM* vm, const char* str, noom_uint_t len) {
	noomV_String* s = (noomV_String*)noomV_allocObj(vm, NOOMV_OSTR, sizeof(noomV_String) + len + 1);
	if (s == 0) return 0;
	noom_memcpy(s->data, str, len);
	s->data[len] = '\0';
	s->len = len;
	s->hash = 0;
	return s;
}

noomV_Function* noomV_allocFunc(noom_LuaVM* vm, noomV_String* chunkname) {
	noomV_Function* f = (noomV_Function*)noomV_allocObj(vm, NOOMV_OFUNC, sizeof(noomV_Function));
	if (f == 0) return 0;
	f->chunkname = chunkname;
	f->env = 0;
	f->code = 0;
	f->consts = 0;
	f->protos = 0;
	f->upvals = 0;
	f->locals = 0;
	f->codesize = 0;
	f->linedefined = 0;
	f->lastlinedefined = 0;
	f->argc = 0;
	f->flags = 0;
	f->constsize = 0;
	f->protosize = 0;
	f->upvalsize = 0;
	f->localsize = 0;
	return f;
}

noomV_Table* noomV_allocTable(noom_LuaVM* vm, noom_uint_t arraylen, noom_uint_t fields) {
	noomV_Table* t = (noomV_Table*)noomV_allocObj(vm, NOOMV_OTABLE, sizeof(noomV_Table));
	if (t == 0) return 0;
	// not computed
	t->len = 0;
	// no metatable
	t->meta = 0;
	// no entries filled
	t->used = 0;
	// bit of space between fields in case of hash collisions to not blast them into O(N) hell
	noom_uint_t cap = fields * 4 + arraylen;
	if(cap == 0) cap = 64; // fuck you malloc(0) semantics
	t->entries = 0;
	t->entrydata = noom_alloc(vm->ctx.allocator, sizeof(noomV_Value), 2 * cap);
	// dw about freeing t, its in the VM heap so it'll get GC'd out
	if (t->entrydata == 0) return 0;
	t->entries = cap;
	for (size_t i = 0; i < cap * 2; i++) {
		t->entrydata[i] = noomV_nil;
	}
	return t;
}

noom_uint_t noomV_rawhashValue(noomV_Value v) {
	switch (v.tag) {
		case NOOMV_VNIL:
			return 0;
		case NOOMV_VINT:
			return v.integer;
		case NOOMV_VBOOL:
			return v.boolean ? 1 : 0;
		case NOOMV_VNUM:
			// TODO: see if we should bitcast instead
			return v.number;
		case NOOMV_VCFUNC:
			return (noom_uint_t)v.cfunc;
		case NOOMV_VLUSER:
			return (noom_uint_t)v.lightuserdata;
		case NOOMV_VOBJ: {
			noomV_Object* o = v.obj;
			if (o->tag != NOOMV_OSTR) return (noom_uint_t)o;

			noomV_String* s = (noomV_String*)o;
			if (s->hash == 0) {
				// https://en.wikipedia.org/wiki/Jenkins_hash_function#one_at_a_time
				noom_uint_t hash = 0;
				for (noom_uint_t i = 0; i < s->len; i++) {
					hash += (unsigned char)s->data[i];
					hash += (hash << 10);
					hash ^= (hash >> 6);
				}
				hash += (hash << 3);
				hash ^= (hash >> 11);
				hash += (hash << 15);
				s->hash = hash;
			}
			return s->hash;
		}
	}
}

bool noomV_isNil(noomV_Value key) { return key.tag == NOOMV_VNIL; }

bool noomV_isLegalKey(noomV_Value key) {
	if (key.tag == NOOMV_VNIL) return 0;
	if (key.tag == NOOMV_VNUM) {
		noom_float_t n = key.number;
		// true for all except NaN, which is an illegal key!
		return n == n;
	}
	return 1;
}

bool noomV_rawequalValue(noomV_Value a, noomV_Value b) {
	// special case: integers and numbers
	if (a.tag == NOOMV_VINT && b.tag == NOOMV_VNUM) {
		return (noom_float_t)a.integer == b.number;
	}
	if (a.tag == NOOMV_VNUM && b.tag == NOOMV_VINT) {
		return a.number == (noom_float_t)b.integer;
	}
	if (a.tag != b.tag) return 0;
	switch (a.tag) {
		case NOOMV_VNIL:
			return 1;
		case NOOMV_VINT:
			return a.integer == b.integer;
		case NOOMV_VBOOL:
			return (a.boolean != 0) == (b.boolean != 0);
		case NOOMV_VNUM:
			return a.number == b.number;
		case NOOMV_VCFUNC:
			return a.cfunc == b.cfunc;
		case NOOMV_VLUSER:
			return a.lightuserdata == b.lightuserdata;
		case NOOMV_VOBJ: {
			noomV_Object* aObj = a.obj;
			noomV_Object* bObj = b.obj;
			if (aObj == bObj) return 1;
			if (aObj->tag != bObj->tag) return 0;
			if (aObj->tag != NOOMV_OSTR) return aObj == bObj;

			noomV_String* strA = (noomV_String*)aObj;
			noomV_String* strB = (noomV_String*)bObj;
			if (strA->len != strB->len) return 0;
			if (strA->hash != 0 && strB->hash != 0 && strA->hash != strB->hash) return 0;
			for (noom_uint_t i = 0; i < strA->len; i++) {
				if (strA->data[i] != strB->data[i]) return 0;
			}
			return 1;
		}
	}
}

noomV_Value noomV_rawgetTable(noomV_Table* t, noomV_Value key) {
	if (!noomV_isLegalKey(key)) return noomV_nil;
	noom_uint_t hash = noomV_rawhashValue(key);
	noom_uint_t start = hash % t->entries;
	for (noom_uint_t i = 0; i < t->entries; i++) {
		noom_uint_t idx = (start + i) % t->entries;
		// unallocated entry, bye-bye
		if (t->entrydata[idx].tag == NOOMV_VNIL) break;
		// isptr on a key means its a tombstone
		if (t->entrydata[idx].isptr) continue;
		if (noomV_rawequalValue(t->entrydata[idx], key)) {
			return t->entrydata[idx + t->entries];
		}
	}
	return noomV_nil;
}

noomV_Value noomV_rawgetiTable(noomV_Table* t, noom_int_t idx) {
	return noomV_rawgetTable(t, (noomV_Value){.tag = NOOMV_VINT, .integer = idx});
}

// TODO: implement
// used should be at most ~80% of entrydata because
// that's standard practice and we're not computer scientists
noom_Exit noomV_rawsetTable(noom_LuaVM* vm, noomV_Table* t, noomV_Value key, noomV_Value val) {
	if (!noomV_isLegalKey(key)) {
		return noom_errorf(vm, "illegal key");
	}
	noom_uint_t target = t->entries * 80 / 100;
	if (t->used > target) {
		// TODO: resize hashtable
	}
	// prevent awkward bugs
	key.isptr = 0;
	key.autoclose = 0;
	val.isptr = 0;
	val.autoclose = 0;
	noom_uint_t hash = noomV_rawhashValue(key);
	noom_uint_t idx = hash % t->entries;
	noom_uint_t count = 0;
	noomV_Value* freshTomb = 0;
	while (count < t->entries) {
		noomV_Value key2 = t->entrydata[idx];
		// tombstone, for creation!
		if (key2.isptr) {
			if (freshTomb == 0) freshTomb = t->entrydata + idx;
			idx++;
			idx %= t->entries;
			count++;
			continue;
		}
		// unallocated!
		if (key2.tag == NOOMV_VNIL) {
			// t->len needs to be an upper bound of where shit can be; otherwise shit bad
			if (key.tag == NOOMV_VINT) {
				if (key.integer > t->len) t->len = key.integer;
			} else if (key.tag == NOOMV_VNUM) {
				// thanks lex for this code. TODO: check if correct here
				if (!(!(INTPTR_MIN <= key.number) || !(key.number < (noom_float_t)INTPTR_MAX) || !(key.number == (noom_int_t)key.number))) {
					// has integer representation.
					noom_int_t integer = key.number;
					if (integer > t->len) t->len = integer;
				}
			}
	
			t->entrydata[idx] = key;
			t->entrydata[idx + t->entries] = val;
			return NOOM_OK;
		}
		if (noomV_rawequalValue(key, key2)) {
			// HOLY SHIET!!!!!
			t->entrydata[idx + t->entries] = val;
			return NOOM_OK;
		}
		idx++;
		idx %= t->entries;
		count++;
	}
	if (freshTomb == 0) return noom_erroroom(vm);
	freshTomb[0] = key;
	freshTomb[t->entries] = val;
	return NOOM_OK;
}

noom_uint_t noomV_rawlenTable(noomV_Table* t) {
	noom_uint_t l = 0, h = t->len;

	while (l < h) {
		const noom_uint_t mid = l + (h - l) / 2 + 1;
		if (noomV_isNil(noomV_rawgetiTable(t, (noom_int_t)mid))) h = mid - 1;
		else l = mid;
	}

	return t->len = l;
}

noomV_Thread* noomV_allocCoroutine(noom_LuaVM* vm) {
	noomV_Thread* thrd = (noomV_Thread*)noomV_allocObj(vm, NOOMV_OTHREAD, sizeof(noomV_Thread));
	if (thrd == 0) return 0;
	thrd->resumedBy = 0;
	thrd->resuming = 0;
	thrd->calldepth = 0;
	thrd->stacklen = 0;
	thrd->stackcap = 32;
	thrd->callcap = 4;
	thrd->errObj = noomV_nil;
	thrd->yielded = -1;

	thrd->calls = noom_alloc(vm->ctx.allocator, sizeof(noomV_CallFrame), thrd->callcap);
	if (thrd->calls == 0) return 0;
	thrd->stack = noom_alloc(vm->ctx.allocator, sizeof(noomV_Value), thrd->stackcap);
	if (thrd->stack == 0) return 0;

	return thrd;
}

void noomV_freeObj(noom_LuaVM* vm, noomV_Object* obj) {
	if (obj->tag == NOOMV_OFUNC) {
		noomV_Function* f = (noomV_Function*)obj;
		noom_free(vm->ctx.allocator, f->consts, sizeof(noomV_Value), f->constsize);
		noom_free(vm->ctx.allocator, f->upvals, sizeof(noomV_UpvalDesc), f->upvalsize);
		noom_free(vm->ctx.allocator, f->locals, sizeof(noomV_LocalDesc), f->localsize);
		noom_free(vm->ctx.allocator, f->protos, sizeof(noomV_Function*), f->protosize);
		noom_free(vm->ctx.allocator, f->code, sizeof(noomV_Inst), f->codesize);
	}
	if (obj->tag == NOOMV_OTABLE) {
		noomV_Table* t = (noomV_Table*)obj;
		noom_free(vm->ctx.allocator, t->entrydata, sizeof(noomV_Value), 2 * t->entries);
	}
	if (obj->tag == NOOMV_OTHREAD) {
		noomV_Thread* thrd = (noomV_Thread*)obj;
		noom_free(vm->ctx.allocator, thrd->stack, sizeof(noomV_Value), thrd->stackcap);
		noom_free(vm->ctx.allocator, thrd->calls, sizeof(noomV_CallFrame), thrd->callcap);
	}
	noom_uint_t size;
	switch (obj->tag) {
		case NOOMV_OSTR:
			size = sizeof(noomV_String) + ((noomV_String*)obj)->len + 1;
			break;
		case NOOMV_OFUNC:
			size = sizeof(noomV_Function);
			break;
		case NOOMV_OCLOSURE:
			size = sizeof(noomV_Closure) + ((noomV_Closure*)obj)->upvalc * sizeof(noomV_Pointer*);
			break;
		case NOOMV_OTABLE:
			size = sizeof(noomV_Table);
			break;
		case NOOMV_OUSERDATA:
			// TODO: figure out the real size
			size = sizeof(noomV_Object);
			break;
		case NOOMV_OPOINTER:
			size = sizeof(noomV_Pointer);
			break;
		case NOOMV_OTHREAD:
			size = sizeof(noomV_Thread);
			break;
	}
	noom_free(vm->ctx.allocator, obj, size, 1);
	vm->objCount--;
}

noom_Exit noomV_pushCallFrame(noom_LuaVM* vm, noomV_Thread* coro, noomV_CallFrame cf) {
	if (coro->calldepth >= NOOM_MAXCALL) {
		return noom_errorf(vm, "stack overflow");
	}
	if (coro->calldepth >= coro->callcap) {
		noom_uint_t newCap = coro->callcap * 2;
		noomV_CallFrame* newCalls = noom_realloc(vm->ctx.allocator, coro->calls, sizeof(noomV_CallFrame), coro->callcap, newCap);
		if (newCalls == 0) return noom_erroroom(vm);
		coro->calls = newCalls;
		coro->callcap = newCap;
	}
	coro->calls[coro->calldepth++] = cf;
	return NOOM_OK;
}

noomV_CallFrame* noomV_topCallFrame(noomV_Thread* coro) {
	if (coro->calldepth == 0) return NULL;
	return &coro->calls[coro->calldepth - 1];
}

noom_Exit noomV_setThreadStackSize(noom_LuaVM* vm, noomV_Thread* coro, noom_int_t stack) {
	if (stack < 0) {
		return noom_errorf(vm, "stack underflow");
	}
	if (stack > NOOM_MAXSTACK) return noom_errorf(vm, "stack overflow");
	if (stack > coro->stackcap) {
		noom_uint_t newCap = coro->stackcap;
		while (newCap < stack) newCap *= 2;

		noomV_Value* newStack = noom_realloc(vm->ctx.allocator, coro->stack, sizeof(noomV_Value), coro->stackcap, newCap);
		if (newStack == 0) return noom_erroroom(vm);
		coro->stack = newStack;
		coro->stackcap = newCap;
	}

	// NIL-ify
	if (coro->stacklen < stack) {
		for (int i = coro->stacklen; i < stack; i++) {
			coro->stack[i] = noomV_nil;
		}
		coro->stacklen = stack;
		return NOOM_OK;
	}
	// close. TODO: actually loop to run __close!
	// Preferably figure out some way to do a linked list of TBC values
	coro->stacklen = stack;
	return NOOM_OK;
}

noom_LuaVM* noom_createVM(noom_Context ctx) {
	noom_LuaVM* vm = noom_alloc(ctx.allocator, sizeof(noom_LuaVM), 1);
	if (vm == 0) return 0;
	// initialize the universe to NULL, handles partial OOMs nicely
	vm->ctx = ctx;
	vm->heap = 0;
	vm->graySet = 0;
	vm->oomVal.tag = NOOMV_VOBJ;
	vm->oomVal.obj = 0;
	vm->globals = 0;
	vm->registry = 0;
	vm->mainThread = 0;
	vm->currentThread = 0;
	vm->objCount = 0;
	vm->gcTarget = 100;
	vm->gcRatio = 2;

	const char* oomStr = "out of memory";
	vm->oomVal.obj = (noomV_Object*)noomV_allocStr(vm, oomStr, noom_strlen(oomStr));
	if (vm->oomVal.obj == 0) goto rip;
	vm->registry = noomV_allocTable(vm, 0, 1);
	if (vm->registry == 0) goto rip;
	vm->globals = noomV_allocTable(vm, 0, 32);
	if (vm->globals == 0) goto rip;

	vm->mainThread = noomV_allocCoroutine(vm);
	if (vm->mainThread == 0) goto rip;

	vm->currentThread = vm->mainThread;

	// goal: put _G in the registry as the _G key
	noomV_String* _G = noomV_allocStr(vm, "_G", 2);
	if (_G == 0) goto rip;

	noomV_Value _GKey = {.tag = NOOMV_VOBJ, .obj = &_G->obj, .isptr = 0, .autoclose = 0};
	noomV_Value _GVal = {.tag = NOOMV_VOBJ, .obj = &vm->globals->obj, .isptr = 0, .autoclose = 0};

	noom_Exit err = noomV_rawsetTable(vm, vm->registry, _GKey, _GVal);
	if (err) goto rip;

	assert(noomV_rawequalValue(noomV_rawgetTable(vm->registry, _GKey), _GVal));

	noom_gc(vm);

	return vm;
rip:
	noom_destroyVM(vm);
	return 0;
}

void noom_destroyVM(noom_LuaVM* vm) {
	noomV_Object* iter = vm->heap;
	while (iter) {
		noomV_Object* cur = iter;
		iter = iter->next;
		noomV_freeObj(vm, cur);
	}
	noom_free(vm->ctx.allocator, vm, sizeof(noom_LuaVM), 1);
}

noom_Exit noomV_pushRawValue(noom_LuaVM* vm, noomV_Value val) {
	noomV_Thread* coro = vm->currentThread;
	if (coro->stacklen >= NOOM_MAXSTACK) {
		return noom_errorf(vm, "stack overflow");
	}
	noom_Exit e = noom_pushnil(vm);
	if (e) return e;
	val.isptr = 0;
	coro->stack[coro->stacklen-1] = val;
	return NOOM_OK;
}

noom_Exit noomV_pushRawObject(noom_LuaVM* vm, noomV_Object* obj) {
	noomV_Value v = noomV_nil;
	v.tag = NOOMV_VOBJ;
	v.obj = obj;
	return noomV_pushRawValue(vm, v);
}

noom_Exit noomV_getStackValue(noom_LuaVM* vm, noom_slot_t slot, noomV_Value* outVal) {
	noomV_Thread* curThread = vm->currentThread;
	size_t stacksize = noom_getstacksize(vm);
	if (slot < 0) slot += stacksize;
	if (slot < 0) {
		return noom_errorf(vm, "stack underflow");
	}
	if (slot >= stacksize) {
		return noom_errorf(vm, "stack overflow");
	}
	if (curThread->calldepth == 0) {
		*outVal = curThread->stack[slot];
	} else {
		noomV_CallFrame* cf = noomV_topCallFrame(curThread);
		*outVal = curThread->stack[cf->funcIdx + 1 + slot];
	}
	if (outVal->isptr) {
		*outVal = outVal->ptr->value;
	}
	return NOOM_OK;
}

noom_Exit noomV_setStackValue(noom_LuaVM* vm, noom_slot_t slot, noomV_Value val) {
	noomV_Thread* curThread = vm->currentThread;
	size_t stacksize = noom_getstacksize(vm);
	if (slot < 0) slot += stacksize;
	if (slot < 0) {
		return noom_errorf(vm, "stack underflow");
	}
	if (slot >= stacksize) {
		return noom_errorf(vm, "stack overflow");
	}

	noom_uint_t idx;
	if (curThread->calldepth == 0) {
		idx = slot;
	} else {
		noomV_CallFrame* cf = noomV_topCallFrame(curThread);
		idx = cf->funcIdx + 1 + slot;
	}

	noomV_Value* target = &curThread->stack[idx];
	if (target->isptr) {
		target->ptr->value = val;
		return NOOM_OK;
	}

	val.isptr = 0;
	*target = val;
	return NOOM_OK;
}

noom_int_t noom_getstacksize(noom_LuaVM* vm) {
	noomV_Thread* cur = vm->currentThread;
	if (cur->calldepth == 0) return cur->stacklen;
	noomV_CallFrame* cf = noomV_topCallFrame(cur);
	return cur->stacklen - cf->funcIdx - 1;
}

noom_Exit noom_setstacksize(noom_LuaVM* vm, noom_int_t amount) {
	noomV_Thread* cur = vm->currentThread;
	if (amount < 0) {
		return noom_errorf(vm, "stack overflow");
	}
	if (cur->calldepth == 0) return noomV_setThreadStackSize(vm, cur, amount);
	noomV_CallFrame* cf = noomV_topCallFrame(cur);
	return noomV_setThreadStackSize(vm, cur, cf->funcIdx + amount + 1);
}

// runs Lua code. May call C code.
noom_Exit noomV_runCodeResumed(noom_LuaVM* vm, noom_Exit status, void* _ctx) {
	// error while resumed
	if (status) return status;
	noomV_Thread* thrd = vm->currentThread;
	size_t pointOfGivingUp = (size_t)_ctx;

	// The interpreter is really just a more complex C function

	while (1) {
		// we yielded
		if (thrd->yielded >= 0) return NOOM_OK;

		noomV_CallFrame* cf = noomV_topCallFrame(thrd);
		// some mf ran this on C code, idiot!
		if (cf->isC) return noom_errorf(vm, "attempt to interpret C code");

		// TODO: use jmp table for performance!!!
		unsigned int varargc = cf->varargc;
		noomV_Function* proto = cf->proto;
		if (cf->pc == 0) {
			// TODO: whatever needs to be done
		}
		noomV_Pointer** upvals = cf->upvals;
		noomV_Inst inst = proto->code[cf->pc++];
		noom_Exit e = NOOM_OK;

		// NOTE: if we want fully resumable Lua code, we gotta figure out how to make error handlers and hooks resumable in this system!
		// This will probably required more info in callframes and perhaps a more complicated C API.

		// printf("%s\n", noomV_disInfo[inst.op].name);
		switch(inst.op) {
		case NOOMV_INSTR_NOP:
		case NOOMV_INSTR_NOP2:
			break;
		case NOOMV_INSTR_PUSHVAL:
			{
				noomV_Value v;
				e = noomV_getStackValue(vm, inst.us + varargc, &v);
				if (e) return e;
				e = noomV_pushRawValue(vm, v);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_PUSHCONST:
			{
				e = noomV_pushRawValue(vm, proto->consts[inst.us]);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_PUSHGLOBAL:
			{
				if (vm->ctx.version != NOOM_VERSION_51) return noom_errorf(vm, "invalid bytecode");
				noomV_Value g = noomV_rawgetTable(proto->env, proto->consts[inst.us]);
				// thrd->stacklen--;
				e = noomV_pushRawValue(vm, g);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_SETGLOBAL:
			{
				if (vm->ctx.version != NOOM_VERSION_51) return noom_errorf(vm, "invalid bytecode");
				noomV_Value value;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &value);
				if (e) return e;
				e = noomV_rawsetTable(vm, proto->env, proto->consts[inst.us], value);
				if (e) return e;
				e = noom_pop(vm);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_SETVAL:
			{
				noomV_Value value;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &value);
				if (e) return e;

				e = noomV_setStackValue(vm, inst.us, value);
				if (e) return e;
				
				e = noom_pop(vm);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_PUSHINT:
			{
				e = noom_pushint(vm, inst.ss);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_PUSHNUM:
			{
				e = noom_pushnumber(vm, ((noom_float_t)inst.ss) / (1 << FIXEDP_FRAC_BITS));
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_PUSHNIL:
			{
				e = noom_pushnils(vm, inst.us+1);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_PUSHBOOLS:
			{
				for (noom_uint_t i = 0; i <= inst.a; i++) {
					unsigned char bit = (inst.us & (1 << i)) != 0; // according to vm spec; correct me if i'm wrong
					e = noom_pushbool(vm, bit);
					if (e) return e;
				}
			}
			break;
		case NOOMV_INSTR_PUSHUPVAL:
			{
				e = noomV_pushRawValue(vm, upvals[inst.us]->value);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_GETTABLE:
			e = noom_gettable(vm);
			if (e) return e;
			break;
		case NOOMV_INSTR_SETTABLE:
			e = noom_settable(vm);
			if (e) return e;
			break;
		case NOOMV_INSTR_SETLIST:
			{
				noomV_Value v;
				e = noomV_getStackValue(vm, -inst.us - 2, &v);
				if (e) return e;

				if (v.tag != NOOMV_VOBJ || v.obj->tag != NOOMV_OTABLE) return noom_errorf(vm, "value is not a table adjksadas");

				noomV_Table* table = (noomV_Table*)v.obj;

				noomV_Value key = noomV_nil;
				key.tag = NOOMV_VINT;
				for (noom_int_t i = 0; i < inst.us; i++) {
					e = noomV_getStackValue(vm, -inst.us - 1 + i, &v);
					if (e) return e;

					key.integer = inst.a + 1 + i;

					e = noomV_rawsetTable(vm, table, key, v);
					if (e) return e;
				}
				if ((e = noom_popn(vm, inst.us + 1))) return e;
			}
			break;
		case NOOMV_INSTR_GETFIELD:
			{
				e = noomV_pushRawValue(vm, proto->consts[inst.us]);
				if (e) return e;

				e = noom_gettable(vm);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_SETFIELD:
			{
				noomV_Value value;
				e = noomV_getStackValue(vm, -1, &value);
				if (e) return e;

				if ((e = noom_pop(vm))) return e;

				e = noomV_pushRawValue(vm, proto->consts[inst.us]);
				if (e) return e;
				e = noomV_pushRawValue(vm, value);
				if (e) return e;

				e = noom_settable(vm);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_PUSHARGS:
			{
				return noom_errorf(vm, "pushargs is unimplemented");
			}
			break;
		case NOOMV_INSTR_CREATETABLE:
			{
				noomV_Object* obj = (noomV_Object*)noomV_allocTable(vm, 0, inst.us);
				if (obj == NULL) return noom_erroroom(vm);

				e = noomV_pushRawObject(vm, obj);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_PUSHCLOSURE:
			{
				return noom_errorf(vm, "pushclosure is unimplemented");
			}
			break;
		case NOOMV_INSTR_CALL:
			{
				noomV_Value value;
				e = noomV_getStackValue(vm, inst.a, &value);
				if (e) return e;
				e = noom_callk(vm, noom_getstacksize(vm) - inst.a - 1, ((noom_int_t)inst.us) - 1, vm->currentThread != vm->mainThread ? noomV_runCodeResumed : NULL, _ctx);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_RET:
			{
				// handled by surrounding noom_callk()
				return noom_return(vm, noom_getstacksize(vm) - inst.us);
			}
			break;
		case NOOMV_INSTR_POP:
			{
				e = noom_popn(vm, inst.us+1);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_OP:
			{
				unsigned char op_type = inst.a;
				unsigned char op = inst.b;
				switch (op_type) {
				case 0:
					if ((e = noom_unaryop(vm, op))) return e;
					break;
				case 1:
					if ((e = noom_binop(vm, op))) return e;
					break;
				default:
					return noom_errorf(vm, "invalid NOOMV_INSTR_OP type %x", op_type);
				}
			}
			break;
		case NOOMV_INSTR_ROTATE:
			{
				e = noom_rotate(vm, inst.a, inst.ss);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_JMP:
			{
				noom_uint_t T = (inst.a << 16) + inst.us;
				cf->pc = T;
			}
			break;
		case NOOMV_INSTR_CJMP:
			{
				noom_uint_t T = (inst.a << 16) + inst.us;
				noomV_Value thingy;
				e = noom_cast2truthy(vm, noom_getstacksize(vm)-1);
				if (e) return e;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &thingy);
				if (e) return e;
				
				if (thingy.tag == NOOMV_VBOOL && thingy.boolean == true) {
					cf->pc = T;
				}

				e = noom_pop(vm);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_CNJMP:
			{
				noom_uint_t T = (inst.a << 16) + inst.us;
				noomV_Value thingy;
				e = noom_cast2truthy(vm, noom_getstacksize(vm)-1);
				if (e) return e;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &thingy);
				if (e) return e;
				
				if (thingy.tag == NOOMV_VBOOL && thingy.boolean == false) {
					cf->pc = T;
				}

				e = noom_pop(vm);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_ITER:
			{
				// TODO: see if should be moved to seperate function; it's big
				noomV_Value i;
				noomV_Value n;
				noomV_Value step;

				// TODO: maybe check enough values are there? i can't be fucked rn
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-3, &i);
				if (e) return e;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-2, &n);
				if (e) return e;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &step);
				if (e) return e;

				e = noomV_pushRawValue(vm, i);
				if (e) return e;
				e = noomV_pushRawValue(vm, step);
				if (e) return e;

				e = noom_binop(vm, NOOM_BIN_ADD);
				if (e) return e;

				// stack is now: i, n, step, new_i
				e = noom_rotate(vm, 4, 1);
				if (e) return e;
				// now: new_i, i, n, step
				e = noom_rotate(vm, 3, 2);
				if (e) return e;
				// now: new_i, n, step, i

				// which is correct!
				// but we aren't done...
				noom_uint_t T = (inst.a << 16) + inst.us;

				// gotta check if are done with looping

				// sike we gotta check the sign first (which direction we're looping in. kill me.)

				// sike we gotta check for zero first
				e = noomV_pushRawValue(vm, step);
				if (e) return e;
				e = noom_pushnumber(vm, 0);
				if (e) return e;

				e = noom_binop(vm, NOOM_BIN_EQL);
				if (e) return e;

				noomV_Value error_c;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &error_c);
				if (e) return e;

				if (error_c.tag != NOOMV_VBOOL) return noom_errorf(vm, "comparison in for loop returned non-boolean");
				bool should_error = error_c.boolean;
				
				e = noom_pop(vm); // can now be removed, as the data has been gotten
				if (e) return e;

				// if this is zero, the loop would never end or never start which are both useless; so just error
				if (should_error) return noom_errorf(vm, "step in 'for' is zero");


				// okay, NOW we check for the sign
				e = noomV_pushRawValue(vm, step);
				if (e) return e;
				e = noom_pushnumber(vm, 0);
				if (e) return e;

				e = noom_binop(vm, NOOM_BIN_GREATER);
				if (e) return e;

				noomV_Value sign_v;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &sign_v);
				if (e) return e;

				if (sign_v.tag != NOOMV_VBOOL) return noom_errorf(vm, "comparison in for loop returned non-boolean");
				bool sign = sign_v.boolean;

				e = noom_pop(vm); // can now be removed, as the data has been gotten
				if (e) return e;
				
				
				e = noomV_pushRawValue(vm, i); // push i again
				if (e) return e;
				e = noomV_pushRawValue(vm, n); // and the limit
				if (e) return e;

				e = noom_binop(vm, sign ? NOOM_BIN_GREATER : NOOM_BIN_LESS); // check if past limit
				if (e) return e;

				noomV_Value check;
				e = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &check);
				if (e) return e;

				if (check.tag != NOOMV_VBOOL) return noom_errorf(vm, "comparison in for loop returned non-boolean");
				bool is_past = check.boolean;
				
				e = noom_pop(vm); // can now be removed, as the data has been gotten
				if (e) return e;

				if (is_past) cf->pc = T;
			}
			break;
		case NOOMV_INSTR_SETSTACK:
			{
				e = noom_setstacksize(vm, inst.us);
				if (e) return e;
			}
			break;
		case NOOMV_INSTR_CONCAT:
			{
				// TODO: put in helper func?
				noom_uint_t amount = inst.us + 1;

				noom_uint_t len = 0;
				
				for (noom_int_t i = amount-1; i >= 0; i--) {
					noomV_Value temp;
					e = noomV_getStackValue(vm, noom_getstacksize(vm)-amount+i, &temp);
					if (e) return e;

					// if (temp.tag != NOOMV_VOBJ) return noom_errorf(vm, "operand to concat is not a string");
					if (temp.tag == NOOMV_VNUM || temp.tag == NOOMV_VINT) {
						e = noom_cast2str(vm, noom_getstacksize(vm)-amount+i);
						if (e) return e;
						
						noomV_Value new_str;
						e = noomV_getStackValue(vm, noom_getstacksize(vm)-amount+i, &new_str);
						if (e) return e;

						// don't think this can happen but whatever
						if (new_str.tag != NOOMV_VOBJ) return noom_errorf(vm, "attempt to concatenate %s value", noomV_typeOfValue(new_str));

						noomV_Object* obj = new_str.obj;
						// same here
						if (obj->tag != NOOMV_OSTR) return noom_errorf(vm, "attempt to concatenate %s value", noomV_typeOfValue(new_str));

						noomV_String* string = (noomV_String*)obj;

						len += string->len;
					} else if (temp.tag == NOOMV_VOBJ) {
						noomV_Object* obj = temp.obj;
						if (obj->tag != NOOMV_OSTR) return noom_errorf(vm, "attempt to concatenate %s value", noomV_typeOfValue(temp));

						noomV_String* string = (noomV_String*)obj;

						len += string->len;
					} else {
						return noom_errorf(vm, "attempt to concatenate %s value", noomV_typeOfValue(temp));
					}
				}

				// shamelessly copy-pasted from allocStr (can't use that because it memcpys and i don't have the shit for that yet)
				noomV_String* s = (noomV_String*)noomV_allocObj(vm, NOOMV_OSTR, sizeof(noomV_String) + len + 1);
				if (s == 0) return noom_erroroom(vm);
				s->len = len;
				s->hash = 0;

				noom_uint_t done = 0;
				// time to copy all the data in. will assume it's all already strings (if it's not something went VERY wrong)
				for (noom_int_t i = amount-1; i >= 0; i--) {
					noomV_Value val;
					e = noomV_getStackValue(vm, noom_getstacksize(vm)-amount+i, &val);
					if (e) return e;

					noomV_String* str = (noomV_String*)val.obj; // again, just assuming

					noom_memcpy(s->data + len - str->len - done, str->data, str->len);
					done += str->len;
				}

				s->data[len] = '\0';

				e = noom_popn(vm, amount);
				if (e) return e;

				noomV_Value output;
				output.tag = NOOMV_VOBJ;
				output.obj = (noomV_Object*)s;

				e = noomV_pushRawValue(vm, output);
				if (e) return e;
			}
			break;
		default:
			{
				if (inst.op < NOOMV_INSTR_NOP2 && (noomV_disInfo[inst.op].name != NULL))
					return noom_errorf(vm, "invalid bytecode: %s", noomV_disInfo[inst.op].name);
				else
					return noom_errorf(vm, "invalid bytecode: 0x%x", inst.op);
			}
			break;
		}
	}
}

noom_Exit noom_pushint(noom_LuaVM* vm, noom_int_t integer) {
	noomV_Value v = noomV_nil;
	v.tag = NOOMV_VINT;
	v.integer = integer;
	return noomV_pushRawValue(vm, v);
}

noom_Exit noom_pushnumber(noom_LuaVM* vm, noom_float_t number) {
	noomV_Value v = noomV_nil;
	v.tag = NOOMV_VNUM;
	v.number = number;
	return noomV_pushRawValue(vm, v);
}

noom_Exit noom_pushbool(noom_LuaVM* vm, bool boolean) {
	noomV_Value v = noomV_nil;
	v.tag = NOOMV_VBOOL;
	v.boolean = boolean;
	return noomV_pushRawValue(vm, v);
}

noom_Exit noom_pushstring(noom_LuaVM* vm, const char* s) {
	return noom_pushlstring(vm, s, noom_strlen(s));
}

noom_Exit noom_pushlstring(noom_LuaVM* vm, const char* s, noom_uint_t len) {
	noomV_Value v = noomV_nil;
	v.tag = NOOMV_VOBJ;
	v.obj = (noomV_Object*)noomV_allocStr(vm, s, len);
	return noomV_pushRawValue(vm, v);
}

noom_Exit noom_pushcclosure(noom_LuaVM* vm, noom_CFunction* f, noom_uint_t upvalues) {
	if (upvalues != 0) return noom_errorf(vm, "pushing closures is unimplemented");

	noomV_Value v = noomV_nil;
	v.tag = NOOMV_VCFUNC;
	v.cfunc = f;
	return noomV_pushRawValue(vm, v);
}

noom_Exit noom_pushglobals(noom_LuaVM* vm) {
	noomV_Value v = noomV_nil;
	v.tag = NOOMV_VOBJ;
	v.obj = (noomV_Object*)vm->globals;
	return noomV_pushRawValue(vm, v);
}

noom_Exit noom_settable(noom_LuaVM* vm) {
	noom_Exit result;
	// noom_Exit noomV_rawsetTable(noom_LuaVM* vm, noomV_Table* t, noomV_Value key, noomV_Value val);
	noomV_Value value;
	noomV_Value key;
	noomV_Value table;
	if (noom_getstacksize(vm) < 3) return noom_errorf(vm, "stack underflow"); // fuck you
	if ((result = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &value))) return result;
	if ((result = noomV_getStackValue(vm, noom_getstacksize(vm)-2, &key))) return result;
	if ((result = noomV_getStackValue(vm, noom_getstacksize(vm)-3, &table))) return result;

	// TODO: use the formatting capabilities to error out with the type obtained!
	if (table.tag != NOOMV_VOBJ) return noom_errorf(vm, "invalid table assignment on non-table value");
	noomV_Object* tobj = table.obj;
	if (tobj->tag != NOOMV_OTABLE) return noom_errorf(vm, "invalid table assignment on non-table value"); // same here? idk man

	if ((result = noomV_rawsetTable(vm, (noomV_Table*)tobj, key, value))) return result;

	return noom_popn(vm, 3);
}

noom_Exit noom_rotate(noom_LuaVM* vm, noom_uint_t count, noom_int_t shift_amount) {
	noom_Exit result; // genuinely who tf let me write this code
	noomV_Value top;

	if (count <= 1) return NOOM_OK; // nothing to do...
	if (noom_getstacksize(vm) < count) return noom_errorf(vm, "stack underflow"); // fuck you

	shift_amount %= count;
	if (shift_amount < 0) shift_amount += count; // idk this probably works lol

	for (noom_uint_t j = 0; j < shift_amount; j++) {

		if ((result = noomV_getStackValue(vm, noom_getstacksize(vm)-1, &top))) return result;

		noomV_Value temp;

		for (noom_int_t i = (count-2); i >= 0; i--) {
			noom_slot_t slot = noom_getstacksize(vm) - count + i;
			noom_slot_t next_slot = slot + 1;

			if ((result = noomV_getStackValue(vm, slot, &temp))) return result;
			if ((result = noomV_setStackValue(vm, next_slot, temp))) return result;
		}

		if ((result = noomV_setStackValue(vm, noom_getstacksize(vm) - count, top))) return result;

	}

	return NOOM_OK;
}

noom_Exit noom_tolstring(noom_LuaVM* vm, noom_slot_t x, const char** s, noom_uint_t* len) {
	noom_Exit result;
	noomV_Value value;
	if ((result = noomV_getStackValue(vm, x, &value))) return result;

	// TODO: use the formatting capabilities to error out with the type obtained!
	if ((value.tag != NOOMV_VOBJ)) return noom_errorf(vm, "expected string value"); // TODO: proper errors
	noomV_Object* obj = value.obj;
	if ((obj->tag != NOOMV_OSTR)) return noom_errorf(vm, "expected string value");

	noomV_String* string = (noomV_String*)obj;

	*s = string->data;
	if (len) *len = string->len;

	return NOOM_OK;
}

noom_Exit noom_cast2truthy(noom_LuaVM* vm, noom_slot_t x) {
	noom_Exit result;
	noomV_Value value;
	if ((result = noomV_getStackValue(vm, x, &value))) return result;

	switch (value.tag) {
		case NOOMV_VBOOL:
			return NOOM_OK;
		case NOOMV_VNIL:
			value.boolean = false;
			break;
		default:
			value.boolean = true;
	}

	value.tag = NOOMV_VBOOL;

	return noomV_setStackValue(vm, x, value);
}

#define ALLOC_STR(vm, name, str) do {if (!((name) = (noomV_Object*)noomV_allocStr((vm), (str), noom_strlen((str))))) return noom_erroroom((vm));} while (0)

noom_Exit noom_cast2num(noom_LuaVM* vm, noom_slot_t x) {
	noom_Exit result;
	noomV_Value value;
	if ((result = noomV_getStackValue(vm, x, &value))) return result;

	switch (value.tag) {
		case NOOMV_VINT:
		case NOOMV_VNUM:
			return NOOM_OK;
		case NOOMV_VOBJ:
			if (value.obj->tag == NOOMV_OSTR) {
				noomV_Value casted = noom_tonumber_except_different_name_so_public_fucking_api_works(((noomV_String*)value.obj)->data, NULL, vm->ctx.version);
				if (noomV_isNil(casted))
					return noom_errorf(vm, "failed to parse string to number while casting");
				noomV_setStackValue(vm, x, casted);
				return NOOM_OK;
			}
		default:
			return noom_errorf(vm, "attempted to cast invalid value to number");
	}
}

noom_Exit noom_cast2str(noom_LuaVM* vm, noom_slot_t x) {
	noom_Exit result;
	noomV_Value value;
	if ((result = noomV_getStackValue(vm, x, &value))) return result;

	char buffer[128];

	switch (value.tag) {
		case NOOMV_VNIL:
			ALLOC_STR(vm, value.obj, "nil");
			break;
		case NOOMV_VBOOL:
			if (value.boolean)
				ALLOC_STR(vm, value.obj, "true");
			else
				ALLOC_STR(vm, value.obj, "false");
			break;
		case NOOMV_VINT:
			stbsp_snprintf(buffer, sizeof(buffer), "%zd", value.integer);
			ALLOC_STR(vm, value.obj, buffer);
			break;
		case NOOMV_VNUM:
			stbsp_snprintf(buffer, sizeof(buffer), "%.14g", value.number);
			int has_e_or_decimal = 0;
			char* ptr = buffer;
			while (*ptr) {
				if (*ptr != '-' && (*ptr < '0' || *ptr > '9'))
					has_e_or_decimal = 1;
				ptr++;
			}
			if (!has_e_or_decimal) {
				ptr[0] = '.';
				ptr[1] = '0';
				ptr[2] = 0;
			}
			ALLOC_STR(vm, value.obj, buffer);
			break;
		case NOOMV_VLUSER:
			stbsp_snprintf(buffer, sizeof(buffer), "userdata: %p", value.lightuserdata);
			ALLOC_STR(vm, value.obj, buffer);
			break;
		case NOOMV_VCFUNC:
			stbsp_snprintf(buffer, sizeof(buffer), "function: %p", value.cfunc);
			ALLOC_STR(vm, value.obj, buffer);
			break;
		case NOOMV_VOBJ:
			switch (value.obj->tag) {
				case NOOMV_OSTR:
					return NOOM_OK;
				case NOOMV_OTABLE:
					stbsp_snprintf(buffer, sizeof(buffer), "table: %p", value.obj);
					ALLOC_STR(vm, value.obj, buffer);
					break;
				case NOOMV_OFUNC:
					stbsp_snprintf(buffer, sizeof(buffer), "function: %p", value.obj);
					ALLOC_STR(vm, value.obj, buffer);
					break;
				case NOOMV_OTHREAD:
					stbsp_snprintf(buffer, sizeof(buffer), "thread: %p", value.obj);
					ALLOC_STR(vm, value.obj, buffer);
					break;
				case NOOMV_OCLOSURE:
					stbsp_snprintf(buffer, sizeof(buffer), "function: %p", value.obj);
					ALLOC_STR(vm, value.obj, buffer);
					break;
				case NOOMV_OUSERDATA:
					stbsp_snprintf(buffer, sizeof(buffer), "userdata: %p", value.obj);
					ALLOC_STR(vm, value.obj, buffer);
					break;
				case NOOMV_OPOINTER:
					return noom_errorf(vm, "somehow got an internal pointer, the VM should be terminated");
			}
			break;
	}

	value.tag = NOOMV_VOBJ;

	return noomV_setStackValue(vm, x, value);
}

noom_Exit noom_unaryop(noom_LuaVM* vm, noom_UnaryOp op) {
	noom_Exit e;
	noomV_Value val = noomV_nil;
	switch (op) {
	case NOOM_UNARY_NEGATE:
		noom_cast2num(vm, -1);
		if ((e = noomV_getStackValue(vm, -1, &val))) return e;
		switch (val.tag) {
		case NOOMV_VINT:
			// cast to unsigned to make overflow defined
			val.integer = -(noom_uint_t)val.integer;
			break;
		case NOOMV_VNUM:
			val.number = -val.number;
			break;
		default:
			return noom_errorf(vm, "attempted to negate value of type %s", noomV_typeOfValue(val));
		}
		break;
	case NOOM_UNARY_BNOT:
		noom_cast2num(vm, -1);
		if ((e = noomV_getStackValue(vm, -1, &val))) return e;
		switch (val.tag) {
		case NOOMV_VINT:
			val.integer = ~val.integer;
			break;
		case NOOMV_VNUM:
			// the second comparison is not <= because of float rounding bullshit
			if (!(INTPTR_MIN <= val.number) || !(val.number < (noom_float_t)INTPTR_MAX)) {
				return noom_errorf(vm, "number has no integer representation");
			}
			val.tag = NOOMV_VINT;
			val.integer = ~(noom_int_t)val.number;
			break;
		default:
			return noom_errorf(vm, "attempted to negate value of type %s", noomV_typeOfValue(val));
		}
		break;
	case NOOM_UNARY_LEN:
		if ((e = noomV_getStackValue(vm, -1, &val))) return e;
		switch (val.tag) {
		case NOOMV_VOBJ:
			switch (val.obj->tag) {
			case NOOMV_OSTR:
				{
					noom_int_t len = ((noomV_String*)val.obj)->len;
					val.tag = NOOMV_VINT;
					val.integer = len;
				}
				break;
			case NOOMV_OTABLE:
				{
					noom_int_t len = noomV_rawlenTable((noomV_Table*)val.obj);
					val.tag = NOOMV_VINT;
					val.integer = len;
				}
				break;
			default:
				return noom_errorf(vm, "attempted to find length of value of type %s", noomV_typeOfValue(val));
			}
			break;
		default:
			return noom_errorf(vm, "attempted to find length of value of type %s", noomV_typeOfValue(val));
		}
		break;
	case NOOM_UNARY_NOT:
		noom_cast2truthy(vm, -1);
		if ((e = noomV_getStackValue(vm, -1, &val))) return e;
		val.boolean = !val.boolean;
		break;
	}
	if ((e = noom_pop(vm))) return e;
	return noomV_pushRawValue(vm, val);
}
noom_Exit noom_binop(noom_LuaVM* vm, noom_BinOp op) {
	noom_Exit e;
	noomV_Value val = noomV_nil;
	noomV_Value a;
	noomV_Value b;
	switch (op) {
	case NOOM_BIN_ADD:
	case NOOM_BIN_SUB:
	case NOOM_BIN_MLT:
	case NOOM_BIN_MOD:
	{
		noom_int_t u;
		noom_int_t v;
		noom_float_t x;
		noom_float_t y;
		bool use_ints = true;
		noom_cast2num(vm, -2);
		noom_cast2num(vm, -1);
		if ((e = noomV_getStackValue(vm, -2, &a))) return e;
		if ((e = noomV_getStackValue(vm, -1, &b))) return e;
		switch (a.tag) {
		case NOOMV_VINT:
			u = a.integer;
			x = a.integer;
			break;
		case NOOMV_VNUM:
			use_ints = false;
			x = a.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform arithmetic operation on value of type %s", noomV_typeOfValue(a));
		}
		switch (b.tag) {
		case NOOMV_VINT:
			v = b.integer;
			y = b.integer;
			break;
		case NOOMV_VNUM:
			use_ints = false;
			y = b.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform arithmetic operation on value of type %s", noomV_typeOfValue(b));
		}

		if (use_ints)
			val.tag = NOOMV_VINT;
		else
			val.tag = NOOMV_VNUM;
		switch (op) {
		case NOOM_BIN_ADD:
			if (use_ints)
				val.integer = (noom_uint_t)u + (noom_uint_t)v;
			else
				val.number = x + y;
			break;
		case NOOM_BIN_SUB:
			if (use_ints)
				val.integer = (noom_uint_t)u - (noom_uint_t)v;
			else
				val.number = x - y;
			break;
		case NOOM_BIN_MLT:
			if (use_ints)
				val.integer = (noom_uint_t)u * (noom_uint_t)v;
			else
				val.number = x * y;
			break;
		case NOOM_BIN_MOD:
			if (use_ints) {
				if (v == 0)
					return noom_errorf(vm, "attempted to perform integer modulo 0");
				if (v == -1)
					val.integer = 0;
				else {
					val.integer = u % v;
					if (val.integer != 0 && (val.integer ^ v) < 0)
						val.integer += v;
				}
			} else
				val.number = fmod(x, y);
			break;
		default:
			return noom_errorf(vm, "how did we get here??? ub? grep for: 12398");
		}

		break;
	}
	case NOOM_BIN_DIV:
	case NOOM_BIN_EXP:
	{
		noom_float_t x;
		noom_float_t y;
		noom_cast2num(vm, -2);
		noom_cast2num(vm, -1);
		if ((e = noomV_getStackValue(vm, -2, &a))) return e;
		if ((e = noomV_getStackValue(vm, -1, &b))) return e;
		switch (a.tag) {
		case NOOMV_VINT:
			x = a.integer;
			break;
		case NOOMV_VNUM:
			x = a.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform arithmetic operation on value of type %s", noomV_typeOfValue(a));
		}
		switch (b.tag) {
		case NOOMV_VINT:
			y = b.integer;
			break;
		case NOOMV_VNUM:
			y = b.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform arithmetic operation on value of type %s", noomV_typeOfValue(b));
		}

		val.tag = NOOMV_VNUM;
		switch (op) {
		case NOOM_BIN_DIV:
			val.number = x / y;
			break;
		case NOOM_BIN_EXP:
			val.number = pow(x, y);
			break;
		default:
			return noom_errorf(vm, "how did we get here??? ub? grep for: 98035");
		}

		break;
	}

	case NOOM_BIN_IDIV:
	{
		noom_int_t x;
		noom_int_t y;
		noom_cast2num(vm, -2);
		noom_cast2num(vm, -1);
		if ((e = noomV_getStackValue(vm, -2, &a))) return e;
		if ((e = noomV_getStackValue(vm, -1, &b))) return e;
		switch (a.tag) {
		case NOOMV_VINT:
			x = a.integer;
			break;
		case NOOMV_VNUM:
			// the second comparison is not <= because of float rounding bullshit
			if (!(INTPTR_MIN <= a.number) || !(a.number < (noom_float_t)INTPTR_MAX)) {
				return noom_errorf(vm, "number has no integer representation");
			}
			x = a.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform arithmetic operation on value of type %s", noomV_typeOfValue(a));
		}
		switch (b.tag) {
		case NOOMV_VINT:
			y = b.integer;
			break;
		case NOOMV_VNUM:
			// the second comparison is not <= because of float rounding bullshit
			if (!(INTPTR_MIN <= b.number) || !(b.number < (noom_float_t)INTPTR_MAX)) {
				return noom_errorf(vm, "number has no integer representation");
			}
			y = b.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform arithmetic operation on value of type %s", noomV_typeOfValue(b));
		}

		if (y == 0)
			return noom_errorf(vm, "attempted to divide by 0");

		val.tag = NOOMV_VINT;
		if (y == -1) {
			val.integer = -(noom_uint_t)x;
			break;
		}

		val.integer = x / y;
		if ((x ^ y) < 0 && x % y != 0)
			val.integer--;

		break;
	}

	case NOOM_BIN_EQL:
	case NOOM_BIN_NEQL:
	{
		val.tag = NOOMV_VBOOL;

		if ((e = noomV_getStackValue(vm, -2, &a))) return e;
		if ((e = noomV_getStackValue(vm, -1, &b))) return e;

		if ((a.tag == NOOMV_VINT || a.tag == NOOMV_VNUM) && (b.tag == NOOMV_VINT || b.tag == NOOMV_VNUM)) {
			// numerical stuff
			if (a.tag == NOOMV_VNUM && b.tag == NOOMV_VNUM) {
				val.boolean = a.number == b.number;
				goto exit;
			}
			if (a.tag == NOOMV_VINT && b.tag == NOOMV_VINT) {
				val.boolean = a.integer == b.integer;
				goto exit;
			}

			if (a.tag == NOOMV_VNUM) {
				// the second comparison is not <= because of float rounding bullshit
				if (!(INTPTR_MIN <= a.number) || !(a.number < (noom_float_t)INTPTR_MAX))
					val.boolean = false;
				else
					val.boolean = ((noom_int_t)a.number) == b.integer;
			} else {
				// the second comparison is not <= because of float rounding bullshit
				if (!(INTPTR_MIN <= b.number) || !(b.number < (noom_float_t)INTPTR_MAX))
					val.boolean = false;
				else
					val.boolean = ((noom_int_t)b.number) == a.integer;
			}
			goto exit;
		}

		if (a.tag != b.tag) {
			val.boolean = false;
			goto exit;
		}

		switch (a.tag) {
		case NOOMV_VINT:
		case NOOMV_VNUM:
			return noom_errorf(vm, "literally impossible code path. here is a thingie you can grep for! djskajlksda");
		case NOOMV_VNIL:
			val.boolean = true;
			break;
		case NOOMV_VBOOL:
			val.boolean = a.boolean == b.boolean;
			break;
		case NOOMV_VLUSER:
			val.boolean = a.lightuserdata == b.lightuserdata;
			break;
		case NOOMV_VCFUNC:
			val.boolean = a.cfunc == b.cfunc;
			break;
		case NOOMV_VOBJ:
			if (a.obj->tag != b.obj->tag) {
				val.boolean = false;
				goto exit;
			}
			switch (a.obj->tag) {
			case NOOMV_OSTR:
				val.boolean = noom_memeq(((noomV_String*)a.obj)->data, ((noomV_String*)a.obj)->len, ((noomV_String*)b.obj)->data, ((noomV_String*)b.obj)->len);
				break;
			default:
				val.boolean = a.obj == b.obj;
			}
		}

	exit:
		if (op == NOOM_BIN_NEQL)
			val.boolean = !val.boolean;
		break;
	}
	case NOOM_BIN_LESS:
	case NOOM_BIN_LESSEQL:
	case NOOM_BIN_GREATER:
	case NOOM_BIN_GREATEREQL:
	{
		noom_int_t u;
		noom_int_t v;
		noom_float_t x;
		noom_float_t y;
		bool use_ints = true;
		noom_cast2num(vm, -2);
		noom_cast2num(vm, -1);
		if ((e = noomV_getStackValue(vm, -2, &a))) return e;
		if ((e = noomV_getStackValue(vm, -1, &b))) return e;
		switch (a.tag) {
		case NOOMV_VINT:
			u = a.integer;
			x = a.integer;
			break;
		case NOOMV_VNUM:
			use_ints = false;
			x = a.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform arithmetic operation on value of type %s", noomV_typeOfValue(a));
		}
		switch (b.tag) {
		case NOOMV_VINT:
			v = b.integer;
			y = b.integer;
			break;
		case NOOMV_VNUM:
			use_ints = false;
			y = b.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform arithmetic operation on value of type %s", noomV_typeOfValue(b));
		}

		val.tag = NOOMV_VBOOL;
		switch (op) {
		case NOOM_BIN_LESS:
			if (use_ints)
				val.boolean = u < v;
			else
				val.boolean = x < y;
			break;
		case NOOM_BIN_LESSEQL:
			if (use_ints)
				val.boolean = u <= v;
			else
				val.boolean = x <= y;
			break;
		case NOOM_BIN_GREATER:
			if (use_ints)
				val.boolean = u > v;
			else
				val.boolean = x > y;
			break;
		case NOOM_BIN_GREATEREQL:
			if (use_ints)
				val.boolean = u >= v;
			else
				val.boolean = x >= y;
			break;
		default:
			return noom_errorf(vm, "how did we get here 2??? ub? grep for: 357458");
		}

		break;
	}
	case NOOM_BIN_BAND:
	case NOOM_BIN_BOR:
	case NOOM_BIN_BXOR:
	case NOOM_BIN_BSHIFTL:
	case NOOM_BIN_BSHIFTR:
	{
		noom_uint_t u;
		noom_uint_t v;
		noom_cast2num(vm, -2);
		noom_cast2num(vm, -1);
		if ((e = noomV_getStackValue(vm, -2, &a))) return e;
		if ((e = noomV_getStackValue(vm, -1, &b))) return e;
		switch (a.tag) {
		case NOOMV_VINT:
			u = a.integer;
			break;
		case NOOMV_VNUM:
			// the second comparison is not <= because of float rounding bullshit
			if (!(INTPTR_MIN <= a.number) || !(a.number < (noom_float_t)INTPTR_MAX) || !(a.number == (noom_int_t)a.number)) {
				return noom_errorf(vm, "number has no integer representation");
			}
			u = (noom_int_t)a.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform bitwise operation on value of type %s", noomV_typeOfValue(a));
		}
		switch (b.tag) {
		case NOOMV_VINT:
			v = b.integer;
			break;
		case NOOMV_VNUM:
			// the second comparison is not <= because of float rounding bullshit
			if (!(INTPTR_MIN <= b.number) || !(b.number < (noom_float_t)INTPTR_MAX)) {
				return noom_errorf(vm, "number has no integer representation");
			}
			v = (noom_int_t)b.number;
			break;
		default:
			return noom_errorf(vm, "attempted to perform bitwise operation on value of type %s", noomV_typeOfValue(b));
		}

		noom_int_t shift = v;

		val.tag = NOOMV_VINT;
		switch (op) {
		case NOOM_BIN_BAND:
			val.integer = u & v;
			break;
		case NOOM_BIN_BOR:
			val.integer = u | v;
			break;
		case NOOM_BIN_BXOR:
			val.integer = u ^ v;
			break;
		case NOOM_BIN_BSHIFTR:
			shift = -shift;
		case NOOM_BIN_BSHIFTL:
			// because a shift greater than the number of
			// bits in our ints is ub for some reason
			// way to go C99!!
			if (shift <= -(noom_int_t)(sizeof(noom_uint_t) * CHAR_BIT) || shift >= (noom_int_t)(sizeof(noom_uint_t) * CHAR_BIT))
				val.integer = 0;
			else if (shift >= 0)
				val.integer = u << shift;
			else
				val.integer = u >> (-shift);
			break;
		default:
			return noom_errorf(vm, "how did we get here??? ub? grep for: 32679");
		}
		break;
	}
	default:
		return noom_errorf(vm, "invalid binary operator: 0x%x", op);
	}
	if ((e = noom_popn(vm, 2))) return e;
	return noomV_pushRawValue(vm, val);
}

noom_Exit noom_callk(noom_LuaVM* vm, noom_uint_t argc, noom_int_t retc, noom_KFunction* f, void* ctx) {
	noomV_Thread* thrd = vm->currentThread;
	if (noom_getstacksize(vm) < argc + 1) {
		return noom_errorf(vm, "stack underflow");
	}
	// TODO: check for __call
	if (noom_typeof(vm, -((noom_int_t)argc) - 1) != NOOM_LUA_TFUNCTION) {
		return noom_errorf(vm, "attempt to call non-function value");
	}
	if (thrd == vm->mainThread && f != NULL) {
		return noom_errorf(vm, "main thread cannot be resumed");
	}
	noomV_CallFrame* topCall = noomV_topCallFrame(thrd);
	noomV_Value v;
	noom_Exit e = noomV_getStackValue(vm, -argc - 1, &v);
	noomV_Pointer** upvals = NULL;

	if(v.tag == NOOMV_VOBJ && v.obj->tag == NOOMV_OCLOSURE) {
		noomV_Closure* c = (noomV_Closure*)v.obj;
		v = c->proto;
		upvals = c->upvals;
	}

	noom_slot_t stack_start = noom_getstacksize(vm);

	if (v.tag == NOOMV_VCFUNC) {
		noomV_CallFrame cf = {
			.funcIdx = thrd->stacklen - argc - 1,
			.returnCount = retc,
			.isC = true,
			.errhandler = noomV_nil,
			.upvals = upvals,
			.resumeFunc = NULL,
			.resumeCtx = NULL,
			.proto = NULL,
			.pc = 0,
			.varargc = 0,
		};

		// noom_Exit noom_CFunction(noom_LuaVM* vm);
		noom_CFunction* cfunc = v.cfunc;

		e = noomV_pushCallFrame(vm, thrd, cf);
		if (e) return e;

		if (topCall != NULL) {
			topCall->resumeFunc = f;
			topCall->resumeCtx = ctx;
		}

		e = cfunc(vm);
		// if (e) return e;
	} else {
		noomV_CallFrame cf = {
			.funcIdx = thrd->stacklen - argc - 1,
			.returnCount = retc,
			.isC = false,
			.errhandler = noomV_nil,
			.upvals = upvals,
			.resumeFunc = NULL,
			.resumeCtx = NULL,
			.proto = NULL,
			.pc = 0,
			.varargc = 0,
		};
		// just assume function, burn with fire later
		noomV_Function* func = (noomV_Function*)v.obj;
		cf.proto = func;
		// cf.resumeCtx = (void *)(size_t)thrd->calldepth;
		// cf.resumeFunc = noomV_runCodeResumed;
		e = noomV_pushCallFrame(vm, thrd, cf);
		if (e) return e;
		// TODO: fix argument count.
		if (topCall != NULL) {
			topCall->resumeFunc = f;
			topCall->resumeCtx = ctx;
		}
		e = noomV_runCodeResumed(vm, NOOM_OK, (void*)(size_t)thrd->calldepth);
	}

	// mf yielded :anger:
	if (e == NOOM_YIELD) return NOOM_YIELD;
	thrd->calldepth--;

	noom_slot_t stack_end = noom_getstacksize(vm);

	noom_int_t return_count = stack_end - stack_start;
	if (return_count < 0) return noom_errorf(vm, "the function ate arguments instead of returning please send help i'm scared");

	noom_Exit result;
	// rotate it all so that we have all the returns before all the other crap
	if ((result = noom_rotate(vm, return_count + argc + 1, return_count))) return result;
	if ((result = noom_popn(vm, argc + 1))) return result;

	if (retc >= 0) {
		if (return_count > retc) {
			// pop more shit because we got the wrong amount
			if ((result = noom_popn(vm, return_count - retc))) return result;
		} else if (retc > return_count) {
			// add some nils cause it wants more shi
			if ((result = noom_pushnils(vm, retc - return_count))) return result;
		}
	}

	return e;
}

noom_Exit noom_return(noom_LuaVM* vm, noom_uint_t retc) {
	noomV_Thread* thrd = vm->currentThread;
	if (thrd->calldepth == 0) return NOOM_OK;
	noomV_CallFrame* cf = noomV_topCallFrame(thrd);
	cf->returnCount = retc;
	return NOOM_OK;
}

noom_LuaType noom_typeof(noom_LuaVM* vm, noom_slot_t x) {
	int curstack = noom_getstacksize(vm);
	if (x >= curstack || x < -curstack) {
		printf("typeof: %d, %d\n", (int)x, curstack);
		return NOOM_LUA_TNIL;
	}
	noomV_Value v;
	noomV_getStackValue(vm, x, &v);
	switch (v.tag) {
	case NOOMV_VNIL:
		return NOOM_LUA_TNIL;
	case NOOMV_VINT:
		return NOOM_LUA_TNUM;
	case NOOMV_VNUM:
		return NOOM_LUA_TNUM;
	case NOOMV_VBOOL:
		return NOOM_LUA_TBOOL;
	case NOOMV_VCFUNC:
		return NOOM_LUA_TFUNCTION;
	case NOOMV_VLUSER:
		return NOOM_LUA_TUSERDATA;
	case NOOMV_VOBJ:
		{
			noomV_Object* obj = v.obj;
			switch (obj->tag) {
			case NOOMV_OSTR:
				return NOOM_LUA_TSTR;
			case NOOMV_OFUNC:
				return NOOM_LUA_TFUNCTION;
			case NOOMV_OTABLE:
				return NOOM_LUA_TTABLE;
			case NOOMV_OPOINTER:
				// ???????
				return NOOM_LUA_TUSERDATA;
			case NOOMV_OTHREAD:
				return NOOM_LUA_TTHREAD;
			case NOOMV_OUSERDATA:
				return NOOM_LUA_TUSERDATA;
			case NOOMV_OCLOSURE:
				return NOOM_LUA_TFUNCTION;
			}
		}
	}
}

// raise the top value as an error
noom_Exit noom_error(noom_LuaVM* vm) {
	noomV_Value v;
	noom_Exit e;
	if ((e = noomV_getStackValue(vm, -1, &v))) return e;
	// TODO: use better val
	if (v.tag == NOOMV_VNIL) v = vm->oomVal;
	vm->currentThread->errObj = v;
	noom_pop(vm);
	return NOOM_ERR;
}

noom_Exit noom_errorstr(noom_LuaVM* vm, const char* s) {
	return noom_errorlstr(vm, s, noom_strlen(s));
}

noom_Exit noom_errorlstr(noom_LuaVM* vm, const char* s, size_t len) {
	noomV_Value val = noomV_nil;
	val.tag = NOOMV_VOBJ;
	val.obj = (noomV_Object*)noomV_allocStr(vm, s, len);
	if (val.obj == NULL) {
		val = vm->oomVal;
	}
	vm->currentThread->errObj = val;
	return NOOM_ERR;
}

noom_Exit noom_errorf(noom_LuaVM* vm, const char* fmt, ...) {
	va_list args;
	va_start(args, fmt);
	int len = stbsp_vsnprintf(NULL, 0, fmt, args);
	va_end(args);

	if (len < 0)
		return noom_errorstr(vm, "formatting error message failed");

	noomV_String* str = (noomV_String*)noomV_allocObj(vm, NOOMV_OSTR, sizeof(noomV_String) + len + 1);
	if (!str) {
		vm->currentThread->errObj = vm->oomVal;
		return NOOM_ERR;
	}
	va_start(args, fmt);
	stbsp_vsnprintf(str->data, len + 1, fmt, args);
	va_end(args);
	str->len = len;
	str->hash = 0;

	noomV_Value val = noomV_nil;
	val.tag = NOOMV_VOBJ;
	val.obj = (noomV_Object*)str;

	vm->currentThread->errObj = val;
	return NOOM_ERR;
}

noom_Exit noom_erroroom(noom_LuaVM* vm) {
	vm->currentThread->errObj = vm->oomVal;
	return NOOM_ERR;
}

// if there is an error object, and it is a string, it will return a pointer to its contents.
// Otherwise, returns NULL.
// Only use this for debugging, does not do a string cast.
const char* noom_getstrerror(noom_LuaVM* vm) {
	noomV_Value curErr = vm->currentThread->errObj;
	if (curErr.tag == NOOMV_VOBJ && curErr.obj->tag == NOOMV_OSTR) {
		noomV_String* s = (noomV_String*)curErr.obj;
		return s->data;
	}
	return NULL;
}

noom_Exit noom_gettable(noom_LuaVM* vm) {
	noomV_Value table, key;
	noom_Exit e;

	if(noom_typeof(vm, -2) != NOOM_LUA_TTABLE) {
		return noom_errorf(vm, "expected a table");
	}

	if((e = noomV_getStackValue(vm, -2, &table))) return e;
	if((e = noomV_getStackValue(vm, -1, &key))) return e;

	// TODO: check metatable
	noomV_Value val = noomV_rawgetTable((noomV_Table*)table.obj, key);
	if((e = noom_popn(vm, 2))) return e;
	return noomV_pushRawValue(vm, val);
}
