{
  inputs.remarkable-sdk.url = "github:cyprienruffino/reNix-devtools";

  outputs = { remarkable-sdk, ... }: {
    devShells = remarkable-sdk.devShells;
  };
}
