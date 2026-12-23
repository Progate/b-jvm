#include "doctest/doctest.h"
#include <climits>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <unordered_map>

#include <arrays.h>
#include <bjvm.h>
extern "C" {
#include <linkage.h>
}

#include "tests-common.h"

using namespace Bjvm::Tests;
using std::array;

constexpr static int testArrayDimensions[] = {7, 8, 9};

TEST_CASE("Multi-dimensional boolean array") {
  auto vm = CreateTestVM();
  auto thr = create_main_thread(vm.get(), default_thread_options());

  auto kind = primitive_classdesc(thr, TYPE_KIND_BOOLEAN);
  for (int i = 0; i < 3; i++) {
    kind = get_or_create_array_classdesc(thr, kind);
  }

  auto array = CreateArray(thr, kind, testArrayDimensions, 3);

  for (int i = 0; i < testArrayDimensions[0]; i++) {
    auto array1 = ReferenceArrayLoad(array, i);

    for (int j = 0; j < testArrayDimensions[1]; j++) {
      auto array2 = ReferenceArrayLoad(array1, j);

      for (int k = 0; k < testArrayDimensions[2]; k++) {
        auto val = ByteArrayLoad(array2, k);
        REQUIRE(val == 0);
      }
    }
  }

  free_thread(thr);
}

TEST_CASE("Linking a multidimensional array prepares every dimension") {
  auto vm = CreateTestVM();
  auto thr = create_main_thread(vm.get(), default_thread_options());
  auto element = bootstrap_lookup_class(thr, STR("java/util/zip/Adler32"));
  REQUIRE(element);
  REQUIRE(element->state == CD_STATE_LOADED);

  auto outer = element;
  for (int i = 0; i < 3; ++i)
    outer = get_or_create_array_classdesc(thr, outer);

  REQUIRE(link_class(thr, outer) == 0);
  auto object_class = bootstrap_lookup_class(thr, STR("java/lang/Object"));
  for (auto dim = outer; dim != element; dim = dim->one_fewer_dim) {
    REQUIRE(dim->state == CD_STATE_LINKED);
    CHECK(instanceof(dim, object_class));
    CHECK(dim->vtable.methods != nullptr);
  }

  free_thread(thr);
}
