#include <memory>
#include <vector>

#include "gtest/gtest.h"
#include "penumbra/interface/stream_provider.h"
#include "penumbra_conformance/conformance.h"
#include "umbra/source/scheme_registry.h"

namespace penumbra::conformance {
namespace {

void ExpectCatalogueRegisters(const StreamProviderCatalogue& catalogue) {
  umbra::source::SchemeRegistry registry;
  for (const auto& provider : catalogue.ByteStreamProviders()) {
    ASSERT_NE(provider, nullptr);
    const auto status = registry.RegisterByteStream(provider);
    ASSERT_TRUE(status.ok()) << status;
    for (const auto& scheme : provider->Schemes()) {
      const auto* entry = registry.Find(scheme);
      ASSERT_NE(entry, nullptr) << scheme;
      EXPECT_EQ(entry->kind, umbra::source::ProviderKind::kByteStream);
      EXPECT_EQ(entry->byte_stream, provider);
    }
  }
  for (const auto& provider : catalogue.ElementaryStreamProviders()) {
    ASSERT_NE(provider, nullptr);
    const auto status = registry.RegisterElementaryStream(provider);
    ASSERT_TRUE(status.ok()) << status;
    for (const auto& scheme : provider->Schemes()) {
      const auto* entry = registry.Find(scheme);
      ASSERT_NE(entry, nullptr) << scheme;
      EXPECT_EQ(entry->kind, umbra::source::ProviderKind::kElementaryStream);
      EXPECT_EQ(entry->elementary_stream, provider);
    }
  }
}

class CountingCatalogue final : public StreamProviderCatalogue {
 public:
  [[nodiscard]] std::vector<std::shared_ptr<ByteStreamProvider>>
  ByteStreamProviders() const override {
    ++byte_calls;
    return {};
  }
  [[nodiscard]] std::vector<std::shared_ptr<ElementaryStreamProvider>>
  ElementaryStreamProviders() const override {
    ++elementary_calls;
    return {};
  }

  mutable int byte_calls = 0;
  mutable int elementary_calls = 0;
};

TEST(StreamProviderCatalogueTest, ReadsEachProviderListOnce) {
  const CountingCatalogue catalogue;
  ExpectCatalogueRegisters(catalogue);
  EXPECT_EQ(catalogue.byte_calls, 1);
  EXPECT_EQ(catalogue.elementary_calls, 1);
}

}

TEST_P(StreamProviderConformance, CatalogueRegistersWithTheSchemeRegistry) {
  Run([&] { ExpectCatalogueRegisters(Harness().UnderTest()); });
}

}
