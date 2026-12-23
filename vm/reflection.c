// VM instantiations of java.lang.reflect.*

#include "arrays.h"
#include "bjvm.h"
#include "objects.h"

#include <cached_classdescs.h>
#include <linkage.h>
#include <reflection.h>

DEFINE_ASYNC(reflect_initialize_field) {
#define thread (self->args.thread)
#define cd (self->args.cd)
#define f (self->args.field)

  classdesc *reflect_Field = cached_classes(thread->vm)->field;
  self->field_mirror = make_handle(thread, new_object(thread, reflect_Field));
  if (!self->field_mirror->obj) { // out of memory
    ASYNC_RETURN_VOID();
  }

#define F ((struct native_Field *)self->field_mirror->obj)
  f->reflection_field = (void *)F;

  F->reflected_field = f;
  object name = MakeJStringFromModifiedUTF8(thread, f->name, true);
  if (!name)
    goto oom;
  F->name = name;
  object mirror = (void *)get_class_mirror(thread, cd);
  if (!mirror)
    goto oom;
  F->clazz = mirror;
  AWAIT(load_class_of_field_descriptor, thread, f->my_class->classloader, f->descriptor);
  // A type that cannot be loaded leaves NoClassDefFoundError pending (as HotSpot does), and the result is not a class
  if (thread->current_exception)
    goto oom;
  mirror = (void *)get_class_mirror(thread, get_async_result(load_class_of_field_descriptor));
  F->type = mirror;
  F->modifiers = f->access_flags;

  // Find runtimevisibleannotations attribute and signature attribute
  for (int i = 0; i < f->attributes_count; ++i) {
    if (f->attributes[i].kind == ATTRIBUTE_KIND_RUNTIME_VISIBLE_ANNOTATIONS) {
      const attribute_runtime_visible_annotations a = f->attributes[i].annotations;
      object annotations = CreatePrimitiveArray1D(thread, TYPE_KIND_BYTE, a.length);
      F->annotations = annotations;
      memcpy(ArrayData(F->annotations), a.data, f->attributes[i].length);
    } else if (f->attributes[i].kind == ATTRIBUTE_KIND_SIGNATURE) {
      const attribute_signature a = f->attributes[i].signature;
      object signature = MakeJStringFromModifiedUTF8(thread, a.utf8, true);
      F->signature = signature;
    }
  }
#undef F

oom:
  drop_handle(thread, self->field_mirror);

#undef thread
#undef cd
#undef f
  ASYNC_END_VOID()
}

// The Class[] of the method's throws clause, or nullptr with an exception pending
static object make_exception_types(vm_thread *thread, const cp_method *method) {
  const attribute_permitted_subclasses *exceptions = nullptr;
  for (int i = 0; i < method->attributes_count; ++i)
    if (method->attributes[i].kind == ATTRIBUTE_KIND_EXCEPTIONS)
      exceptions = &method->attributes[i].exceptions;
  int count = exceptions ? exceptions->entries_count : 0;
  handle *array = make_handle(thread, CreateObjectArray1D(thread, cached_classes(thread->vm)->klass, count));
  for (int i = 0; array->obj && i < count; ++i) {
    if (resolve_class_impl(thread, exceptions->entries[i], method->my_class->classloader)) {
      drop_handle(thread, array);
      return nullptr;
    }
    object mirror = (void *)get_class_mirror(thread, exceptions->entries[i]->classdesc);
    ReferenceArrayStore(array->obj, i, mirror);
  }
  object result = array->obj;
  drop_handle(thread, array);
  return result;
}

DEFINE_ASYNC(reflect_initialize_constructor) {
#define method (self->args.method)
#define thread (self->args.thread)
#define cd (self->args.cd)

  DCHECK(method->is_ctor, "Method is not a constructor");
  classdesc *reflect_Constructor = cached_classes(thread->vm)->constructor;

  method->reflection_ctor = (void *)new_object(thread, reflect_Constructor);

  handle *result = make_handle(thread, (void *)method->reflection_ctor);
#define C ((struct native_Constructor *)result->obj)
  C->reflected_ctor = method;
  object mirror = (void *)get_class_mirror(thread, cd);
  C->clazz = mirror;
  C->modifiers = method->access_flags;
  object parameterTypes =
      CreateObjectArray1D(thread, cached_classes(thread->vm)->klass, method->descriptor->args_count);
  C->parameterTypes = parameterTypes;
  C->slot = (s32)method->my_index;

  for (int i = 0; i < method->attributes_count; ++i) {
    const attribute *attr = method->attributes + i;
    if (attr->kind == ATTRIBUTE_KIND_RUNTIME_VISIBLE_ANNOTATIONS) {
      object value = CreateByteArray(thread, attr->annotations.data, attr->annotations.length);
      C->annotations = value;
    } else if (attr->kind == ATTRIBUTE_KIND_RUNTIME_VISIBLE_PARAMETER_ANNOTATIONS) {
      object value = CreateByteArray(thread, attr->parameter_annotations.data, attr->parameter_annotations.length);
      C->parameterAnnotations = value;
    } else if (attr->kind == ATTRIBUTE_KIND_SIGNATURE) {
      object value = MakeJStringFromModifiedUTF8(thread, attr->signature.utf8, true);
      C->signature = value;
    }
  }

  if (!thread->current_exception) {
    object exceptionTypes = make_exception_types(thread, method);
    C->exceptionTypes = exceptionTypes;
  }

  for (int i = 0; !thread->current_exception && i < method->descriptor->args_count; ++i) {
    slice desc = method->descriptor->args[i].unparsed;
    AWAIT(load_class_of_field_descriptor, thread, method->my_class->classloader, desc);
    if (thread->current_exception)
      break;
    struct native_Class *type = (void *)get_class_mirror(thread, get_async_result(load_class_of_field_descriptor));
    ((struct native_Class **)ArrayData(C->parameterTypes))[i] = type;
  }

#undef C
  // Do not leave a half-filled Constructor cached for the next caller
  if (thread->current_exception)
    method->reflection_ctor = nullptr;
  drop_handle(thread, result);

#undef method
#undef thread
#undef cd
  ASYNC_END_VOID()
}

DEFINE_ASYNC(reflect_initialize_method) {
  classdesc *reflect_Method = cached_classes(self->args.thread->vm)->method;

#define method (self->args.method)
#define thread (self->args.thread)
#define cd (self->args.cd)

  DCHECK(!method->is_ctor && !method->is_clinit, "Method is a constructor or <clinit>");

  self->result = make_handle(thread, new_object(thread, reflect_Method));

#define M ((struct native_Method *)self->result->obj)

  M->reflected_method = method;
  M->modifiers = method->access_flags;

  object name = MakeJStringFromModifiedUTF8(thread, method->name, true);
  if (!name)
    goto oom;
  M->name = name;
  object mirror = (void *)get_class_mirror(thread, cd);
  if (!mirror)
    goto oom;
  M->clazz = mirror;

  for (int i = 0; i < method->attributes_count; ++i) {
    const attribute *attr = method->attributes + i;
    object obj;
    if (attr->kind == ATTRIBUTE_KIND_RUNTIME_VISIBLE_ANNOTATIONS) {
      obj = CreateByteArray(thread, attr->annotations.data, attr->annotations.length);
      M->annotations = obj;
    } else if (attr->kind == ATTRIBUTE_KIND_RUNTIME_VISIBLE_PARAMETER_ANNOTATIONS) {
      obj = CreateByteArray(thread, attr->parameter_annotations.data, attr->parameter_annotations.length);
      M->parameterAnnotations = obj;
    } else if (attr->kind == ATTRIBUTE_KIND_ANNOTATION_DEFAULT) {
      obj = CreateByteArray(thread, attr->annotation_default.data, attr->annotation_default.length);
      M->annotationDefault = obj;
    } else if (attr->kind == ATTRIBUTE_KIND_SIGNATURE) {
      obj = MakeJStringFromModifiedUTF8(thread, attr->signature.utf8, true);
      M->signature = obj;
    } else {
      continue;
    }
    if (!obj)
      goto oom;
  }

  object parameterTypes =
      CreateObjectArray1D(thread, cached_classes(thread->vm)->klass, method->descriptor->args_count);
  if (!parameterTypes)
    goto oom;
  M->parameterTypes = parameterTypes;
  for (int i = 0; i < method->descriptor->args_count; ++i) {
    slice desc = method->descriptor->args[i].unparsed;
    AWAIT(load_class_of_field_descriptor, thread, method->my_class->classloader, desc);
    if (thread->current_exception)
      goto oom;
    object mirror = (void *)get_class_mirror(thread, get_async_result(load_class_of_field_descriptor));
    if (!mirror)
      goto oom;
    ((void **)ArrayData(M->parameterTypes))[i] = mirror;
  }

  slice ret_desc = method->descriptor->return_type.unparsed;
  AWAIT(load_class_of_field_descriptor, thread, method->my_class->classloader, ret_desc);
  if (thread->current_exception)
    goto oom;
  mirror = (void *)get_class_mirror(thread, get_async_result(load_class_of_field_descriptor));
  if (!mirror)
    goto oom;
  M->returnType = mirror;
  object exceptionTypes = make_exception_types(thread, method);
  if (!exceptionTypes)
    goto oom;
  M->exceptionTypes = exceptionTypes;
  M->slot = (s32)method->my_index;

  method->reflection_method = (void *)M;

oom: // OOM while creating the Method
  drop_handle(thread, self->result);

#undef M
#undef thread
#undef method
#undef cd
  ASYNC_END_VOID()
}

DEFINE_ASYNC(reflect_create_record_component) {
#define thread (self->args.thread)
#define cd (self->args.cd)
#define component (self->args.component)
#define RC (self->result->obj)

  classdesc *RecordComponent = bootstrap_lookup_class(thread, STR("java/lang/reflect/RecordComponent"));
  if (!RecordComponent || link_class(thread, RecordComponent))
    ASYNC_RETURN(nullptr);
  self->result = make_handle(thread, new_object(thread, RecordComponent));
  if (!RC)
    goto fail;

  StoreFieldObject(RC, "java/lang/Class", "clazz", (void *)get_class_mirror(thread, cd));
  object value = MakeJStringFromModifiedUTF8(thread, component->name, true);
  if (!value)
    goto fail;
  StoreFieldObject(RC, "java/lang/String", "name", value);

  AWAIT(load_class_of_field_descriptor, thread, cd->classloader, component->descriptor);
  if (thread->current_exception)
    goto fail;
  value = (void *)get_class_mirror(thread, get_async_result(load_class_of_field_descriptor));
  StoreFieldObject(RC, "java/lang/Class", "type", value);

  // The accessor is the method of the component's name that takes nothing and returns the component's type
  INIT_STACK_STRING(accessor_descriptor, MAX_CF_NAME_LENGTH + 4);
  accessor_descriptor = bprintf(accessor_descriptor, "()%.*s", fmt_slice(component->descriptor));
  self->accessor = method_lookup(cd, component->name, accessor_descriptor, false, false);
  if (self->accessor) {
    if (!self->accessor->reflection_method) {
      AWAIT(reflect_initialize_method, thread, cd, self->accessor);
      if (thread->current_exception)
        goto fail;
    }
    StoreFieldObject(RC, "java/lang/reflect/Method", "accessor", (void *)self->accessor->reflection_method);
  }

  for (int i = 0; i < component->attributes_count; ++i) {
    const attribute *attr = component->attributes + i;
    if (attr->kind == ATTRIBUTE_KIND_SIGNATURE) {
      value = MakeJStringFromModifiedUTF8(thread, attr->signature.utf8, true);
      if (value)
        StoreFieldObject(RC, "java/lang/String", "signature", value);
    } else if (attr->kind == ATTRIBUTE_KIND_RUNTIME_VISIBLE_ANNOTATIONS) {
      value = CreateByteArray(thread, attr->annotations.data, attr->annotations.length);
      if (value)
        __obj_store_field(RC, STR("annotations"), (stack_value){.obj = value}, STR("[B"));
    } else if (attr->kind == ATTRIBUTE_KIND_RUNTIME_VISIBLE_TYPE_ANNOTATIONS) {
      value = CreateByteArray(thread, attr->type_annotations.data, attr->type_annotations.length);
      if (value)
        __obj_store_field(RC, STR("typeAnnotations"), (stack_value){.obj = value}, STR("[B"));
    } else {
      continue;
    }
    if (!value)
      goto fail;
  }

  value = RC;
  drop_handle(thread, self->result);
  ASYNC_RETURN(value);

fail:
  drop_handle(thread, self->result);

#undef RC
#undef thread
#undef cd
#undef component
  ASYNC_END(nullptr);
}

static obj_header *get_method_parameters(vm_thread *thread, cp_method *method,
                                              attribute_method_parameters mparams) {
  classdesc *Parameter = cached_classes(thread->vm)->parameter;
  handle *params = make_handle(thread, CreateObjectArray1D(thread, Parameter, mparams.count));
  if (!params->obj)
    return nullptr;

  handle *parameter = nullptr;
  obj_header *result = nullptr;
  for (int j = 0; j < mparams.count; ++j) {
    drop_handle(thread, parameter);
    parameter = make_handle(thread, new_object(thread, Parameter));

#define P ((struct native_Parameter *)parameter->obj)

    if (!P)
      goto oom;
    object name = MakeJStringFromModifiedUTF8(thread, mparams.params[j].name, true);
    P->name = name;
    if (!P->name)
      goto oom;
    P->executable = method->reflection_method ? (void *)method->reflection_method : (void *)method->reflection_ctor;
    DCHECK(P->executable); // we should have already initialised the method

    P->index = j;
    P->modifiers = mparams.params[j].access_flags;

    ReferenceArrayStore(params->obj, j, parameter->obj);
  }

  result = params->obj; // Success!

oom:
  drop_handle(thread, params);
  drop_handle(thread, parameter);
  return result;
}

obj_header *reflect_get_method_parameters(vm_thread *thread, cp_method *method) {
  for (int i = 0; i < method->attributes_count; ++i) {
    const attribute *attr = method->attributes + i;
    if (attr->kind == ATTRIBUTE_KIND_METHOD_PARAMETERS) {
      return get_method_parameters(thread, method, attr->method_parameters);
    }
  }
  return nullptr; // none to be found :(
}