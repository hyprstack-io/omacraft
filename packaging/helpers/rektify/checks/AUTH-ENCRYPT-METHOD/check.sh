. "$REKTIFY_LIB"
method=$(awk '$1 == "ENCRYPT_METHOD" { print toupper($2) }' /etc/login.defs | tail -n 1)
echo "ENCRYPT_METHOD = ${method:-unset}"
case $method in
    YESCRYPT|SHA512) pass ;;
    *) fail ;;
esac
