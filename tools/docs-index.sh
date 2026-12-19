# Writes the documentation site's home page (docs/index.md) from README.md,
# so that the README stays the one source. Its links are relative to the
# repository root: links into docs/ become links between site pages, and
# links to other files in the repository go to GitHub.
#   docs-index [README.md] [docs/index.md]

readme=${1:-README.md}
out=${2:-docs/index.md}
repo=https://github.com/eliandoran/nixos-config-ideapad-5-2in1-14q8x9

{
  echo "<!-- Generated from README.md by tools/docs-index.sh; edit the README. -->"
  echo
  # Links into docs/ are marked first, so that the GitHub rules skip them.
  sed -E \
    -e 's#\]\(docs/\)#](\#documentation)#g' \
    -e 's#\]\(docs/#](@DOCS@#g' \
    -e "s#\]\(([^):#@][^):]*/)\)#](${repo}/tree/main/\1)#g" \
    -e "s#\]\(([^):#@/][^):]*)\)#](${repo}/blob/main/\1)#g" \
    -e 's#\]\(@DOCS@#](#g' \
    "$readme"
} >"$out"
