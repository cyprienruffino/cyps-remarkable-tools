{
  inputs.remarkable-sdk.url = "github:cyprienruffino/remarkable-appload-devtools";

  outputs = { remarkable-sdk, ... }: {
    devShells = remarkable-sdk.devShells;
  };
}
